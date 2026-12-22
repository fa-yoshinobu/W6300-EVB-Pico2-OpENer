using System.Collections.ObjectModel;
using System.Windows;
using System.Windows.Controls;

sealed class Pair(string label) : Observable
{
    public string Label => label;
    public string Value { get; private set; } = "―";
    public void Set(string value)
    {
        if (value == Value) return;
        Value = value;
        Changed(nameof(Value));
    }
}

sealed class ConnectionView : Observable
{
    static readonly string[] Labels =
    [
        "相手 IP", "相手 Vendor ID / シリアル", "コネクションシリアル", "トランスポート",
        "RPI  O→T / T→O", "実測  受信 / 送信", "シーケンス番号  受信 / 送信", "タイムアウトまで / 設定",
        "コネクション ID  O→T", "コネクション ID  T→O", "Assembly  O→T / T→O", "T→O の送信方式"
    ];
    readonly Queue<(uint Time, uint Received, uint Sent)> samples = new();
    public (int, uint, uint) Key { get; }
    public Pair[] Pairs { get; } = [.. Labels.Select(l => new Pair(l))];
    public string Title { get; }
    public string State { get; private set; } = "";

    public ConnectionView(EipConnection c)
    {
        Key = KeyOf(c);
        Title = EipText.ConnectionType(c.Type);
    }

    public static (int, uint, uint) KeyOf(EipConnection c) => (c.Serial, c.OriginatorSerial, c.TToOId);

    public void Update(EipConnection c, uint time)
    {
        State = EipText.ConnectionState(c.State);
        Changed(nameof(State));
        // Average over about two seconds.
        if (samples.Count == 0 || samples.Last().Time != time) samples.Enqueue((time, c.Received, c.Sent));
        while (samples.Count > 2 && time - samples.Peek().Time > 2200) samples.Dequeue();
        var (oldTime, received, sent) = samples.Peek();
        double seconds = (time - oldTime) / 1000.0;
        string rate = !c.IsIo ? "―" : seconds < 0.4 ? "計測中" : $"{(c.Received - received) / seconds:F1} / {(c.Sent - sent) / seconds:F1} 回/秒";
        string[] values =
        [
            c.Ip, $"{c.Vendor} / {c.OriginatorSerial:X8}", $"{c.Serial:X4}", $"Class {c.TransportClass}",
            $"{c.OToTRpi / 1000.0:0.###} / {c.TToORpi / 1000.0:0.###} ms", rate, c.IsIo ? $"{c.Received} / {c.Sent}" : "―", $"{c.WatchdogMs} / {c.TimeoutMs} ms",
            $"{c.OToTId:X8}", $"{c.TToOId:X8}", c.IsIo ? $"{c.ConsumedInstance} / {c.ProducedInstance}" : "―", c.IsIo ? c.Multicast ? "マルチキャスト" : "ユニキャスト" : "―"
        ];
        for (int i = 0; i < values.Length; i++) Pairs[i].Set(values[i]);
    }
}

sealed record EventView(string Time, string What, string Ip, string Code, string Meaning, bool Bad)
{
    public static EventView From(EipEvent e, DateTime time)
    {
        string at = time.ToString("HH:mm:ss.f");
        if (e.Kind != 0)
        {
            string what = e.Kind switch { 1 => "I/O 接続を開始", 2 => "I/O 接続のタイムアウト", _ => "I/O 接続を終了" };
            string kind = e.ClassId switch { 150 => "Exclusive Owner", 152 => "Input Only", 153 => "Listen Only", _ => "Assembly " + e.ClassId };
            return new(at, what, "", "", kind, e.Kind == 2);
        }
        string service = EipText.Service(e.Service) + (e.Service is 0x54 or 0x5B or 0x4E ? "" : $" (Class 0x{e.ClassId:X2})");
        string meaning = EipText.General(e.General) + (e.Extended != 0 ? ": " + EipText.Extended(e.Extended) : "");
        return new(at, service, e.Ip, $"{e.General:X2}" + (e.Extended != 0 ? $" / {e.Extended:X4}" : ""), meaning, e.General != 0);
    }
}

public partial class StatusView : UserControl
{
    readonly Pair[] summary =
    [
        new("Identity ステータス"), new("ステータスの意味"), new("フラグ"), new("装置の状態"),
        new("PLC のモード (Run/Idle)"), new("セッション / コネクション"), new("要求 / エラー応答"), new("稼働時間"),
        new("Forward Open  成功 / 失敗"), new("Forward Close"), new("I/O タイムアウト"), new("最後の I/O 終了理由"),
    ];
    readonly ObservableCollection<ConnectionView> connections = [];
    readonly ObservableCollection<EventView> events = [];

    public StatusView()
    {
        InitializeComponent();
        Summary.ItemsSource = summary;
        Connections.ItemsSource = connections;
        Events.ItemsSource = events;
    }

    internal void Show(EipStatus s)
    {
        bool io = s.Connections.Any(c => c.Type == 2);
        foreach (var e in s.NewEvents)
        {
            // Signed, because an event can be newer than the last status update.
            events.Insert(0, EventView.From(e, DateTime.Now.AddMilliseconds(-(int)(s.TimeMs - e.TimeMs))));
            if (e.Kind is 2 or 3) summary[11].Set(e.Kind == 2 ? "タイムアウト" : "切断");
        }
        while (events.Count > 500) events.RemoveAt(events.Count - 1);
        string[] values =
        [
            $"0x{s.Identity:X4}",
            // OpENer keeps the last value after the connection ends.
            EipText.IdentityExtended(s.Identity) + (s.Identity >> 4 & 15) switch { 6 or 7 when !s.Connections.Any(c => c.IsIo) => " (切断前の値)", _ => "" }, EipText.IdentityFlags(s.Identity), EipText.DeviceState(s.State),
            !io ? "Owner 接続なし" : s.RunIdle is uint r ? ((r & 1) != 0 ? "RUN" : "IDLE") + $" (0x{r:X8})" : "未受信",
            $"{s.Sessions} / {s.ConnectionCount}", $"{s.Requests:N0} / {s.Errors:N0}", TimeSpan.FromSeconds(s.TimeMs / 1000).ToString(),
            $"{s.Opens} / {s.OpenFailures}", s.Closes.ToString(), s.Timeouts.ToString()
        ];
        for (int i = 0; i < values.Length; i++) summary[i].Set(values[i]);

        var keys = s.Connections.Select(ConnectionView.KeyOf).ToHashSet();
        for (int i = connections.Count - 1; i >= 0; i--) if (!keys.Contains(connections[i].Key)) connections.RemoveAt(i);
        foreach (var c in s.Connections)
        {
            var view = connections.FirstOrDefault(v => v.Key == ConnectionView.KeyOf(c));
            if (view == null) connections.Add(view = new ConnectionView(c));
            view.Update(c, s.TimeMs);
        }
        NoConnections.Visibility = connections.Count == 0 ? Visibility.Visible : Visibility.Collapsed;
    }

    void ClearClick(object sender, RoutedEventArgs e) => events.Clear();
}
