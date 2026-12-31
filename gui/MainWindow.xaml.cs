using System.Buffers.Binary;
using System.Globalization;
using System.IO;
using System.Windows;
using System.Windows.Controls;
using System.Windows.Input;
using System.Windows.Media;
using System.Windows.Threading;

public partial class MainWindow : Window
{
    static readonly (string Name, int Size)[] Types =
        [("BYTE  1 バイト", 1), ("UINT  2 バイト", 2), ("INT  2 バイト", 2), ("UDINT  4 バイト", 4), ("DINT  4 バイト", 4), ("REAL  4 バイト", 4)];
    static readonly Brush Idle = new SolidColorBrush(Color.FromRgb(0xAE, 0xB8, 0xC2));

    readonly ByteRow[] inputs = [.. Enumerable.Range(0, 16).Select(i => new ByteRow(i))];
    readonly ByteRow[] outputs = [.. Enumerable.Range(0, 8).Select(i => new ByteRow(i))];
    readonly RowGroup[] groups;
    readonly DispatcherTimer watcher = new() { Interval = TimeSpan.FromSeconds(1) };
    string? lastSeen; // Connects once each time the board appears.
    string hexBefore = "";
    bool connecting;
    bool closed;
    Link? link;

    public MainWindow()
    {
        InitializeComponent();
        groups =
        [
            new("折り返し", inputs[..8], _ => ""),
            new("カウンタ", inputs[8..12], b => BinaryPrimitives.ReadUInt32LittleEndian(b.AsSpan(8)).ToString("N0")),
            new("温度", inputs[12..14], b => BinaryPrimitives.ReadInt16LittleEndian(b.AsSpan(12)) is var t && t == short.MinValue ? "取得できません" : $"{t / 10.0:F1} ℃"),
            new("稼働時間", inputs[14..16], b => $"{BinaryPrimitives.ReadUInt16LittleEndian(b.AsSpan(14)):N0} 秒"),
        ];
        InputGroups.ItemsSource = groups;
        Outputs.ItemsSource = outputs;
        TypeBox.ItemsSource = Types.Select(t => t.Name);
        TypeBox.SelectedIndex = 2;
        LoadPorts();
        watcher.Tick += (_, _) => Watch();
        Loaded += (_, _) => { Watch(); watcher.Start(); };
        Closed += (_, _) => { closed = true; link?.Dispose(); };
    }

    void Watch()
    {
        string? found = BoardPorts.Find();
        bool appeared = found != null && found != lastSeen;
        lastSeen = found;
        if (link != null || connecting || !appeared) return;
        LoadPorts();
        Connect();
    }

    void LoadPorts()
    {
        object? preferred = BoardPorts.Find() ?? Ports.SelectedItem;
        string[] all = BoardPorts.All();
        Ports.ItemsSource = all;
        Ports.SelectedItem = preferred ?? (all.Length == 1 ? all[0] : null);
    }

    void PortsOpened(object? sender, EventArgs e) => LoadPorts();

    void ConnectClick(object sender, RoutedEventArgs e)
    {
        if (link == null) Connect();
        else Disconnect("切断しました。固定した値はボードに残っています");
    }

    // A silent port takes over a second to give up, so open it off the UI thread.
    async void Connect()
    {
        if (connecting) return;
        if (Ports.SelectedItem is not string name)
        {
            Message.Text = "COMポートを選んでください";
            return;
        }
        connecting = true;
        ConnectButton.IsEnabled = Ports.IsEnabled = false;
        try
        {
            var opened = await Task.Run(() => new Link(name));
            if (closed)
            {
                opened.Dispose();
                return;
            }
            opened.Received += s => Post(opened, () => ShowState(s));
            opened.StatusReceived += s => Post(opened, () => Status.Show(s));
            opened.Failed += text => Post(opened, () =>
            {
                Disconnect("通信が切れました: " + text);
                lastSeen = null; // Reconnect when the board answers again.
            });
            link = opened;
            opened.Start();
            BoardPorts.Remember(name);
            UsbText.Text = "USB 接続中 (" + name + ")";
            BoardText.Text = opened.Board switch { "W6300" => "W6300-EVB-Pico2", "P4" => "ESP32-P4-ETH", var other => other };
            OutputNote.Text = "PLC が書いた値です(表示のみ)" + (opened.Board == "W6300" ? "。0 のビット 0 が基板の LED です" : "");
            Message.Text = "固定した値は、GUI を閉じてもボードの電源を切るまで PLC に送られ続けます";
            SetConnected(true);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException or TimeoutException or InvalidOperationException)
        {
            Message.Text = "接続できません: " + e.Message;
            lastSeen = null; // The port may not be ready yet, so try again.
        }
        finally
        {
            connecting = false;
            ConnectButton.IsEnabled = true;
            Ports.IsEnabled = link == null;
        }
    }

    // Drops late events from a link that has already been replaced.
    void Post(Link source, Action action) => Dispatcher.BeginInvoke(() => { if (link == source) action(); });

    void Disconnect(string reason)
    {
        link?.Dispose();
        link = null;
        UsbText.Text = "USB 未接続";
        PlcText.Text = "PLC ―";
        PlcLamp.Fill = Idle;
        Message.Text = reason;
        SetConnected(false);
    }

    void SetConnected(bool on)
    {
        ConnectButton.Content = on ? "切断" : "接続";
        ConnectButton.Style = (Style)FindResource(on ? typeof(Button) : "Primary");
        Ports.IsEnabled = !on;
        Panels.IsEnabled = on;
        Panels.Opacity = on ? 1 : 0.5;
        UsbLamp.Fill = on ? (Brush)FindResource("On") : Idle;
    }

    void ShowState(IoState s)
    {
        for (int i = 0; i < inputs.Length; i++) inputs[i].Update(s.Inputs[i], (s.Forced >> i & 1) != 0);
        for (int i = 0; i < outputs.Length; i++) outputs[i].Update(s.Outputs[i], false);
        foreach (var group in groups) group.Update(s.Inputs);
        ReleaseAll.IsEnabled = s.Forced != 0;
        PlcText.Text = "PLC " + s.Network switch { 0 => "LAN 未接続", 1 => "未接続", 2 => "接続中", 3 => "タイムアウト", _ => "―" };
        PlcLamp.Fill = s.Network switch { 2 => (Brush)FindResource("On"), 3 => (Brush)FindResource("Fixed"), _ => Idle };
    }

    static T Item<T>(object sender) => (T)((FrameworkElement)sender).DataContext;

    void Force(ByteRow row, byte value)
    {
        if (link == null) return;
        link.Force(row.Index, [value]);
        row.Update(value, true); // Keeps quick successive clicks consistent.
    }

    void BitClick(object sender, RoutedEventArgs e)
    {
        var cell = Item<BitCell>(sender);
        Force(cell.Row, (byte)(cell.Row.Value ^ 1 << cell.Bit));
    }

    void ModeClick(object sender, RoutedEventArgs e)
    {
        var row = Item<ByteRow>(sender);
        if (row.Forced)
        {
            link?.Release(row.Index, 1);
            Message.Text = $"バイト {row.Index} を自動に戻しました";
        }
        else Force(row, row.Value);
    }

    void ReleaseAllClick(object sender, RoutedEventArgs e)
    {
        link?.Release(0, 16);
        Message.Text = "すべて自動に戻しました";
    }

    void HexFocused(object sender, KeyboardFocusChangedEventArgs e)
    {
        var box = (TextBox)sender;
        Item<ByteRow>(sender).Editing = true;
        hexBefore = box.Text;
        box.SelectAll();
    }

    void HexLeft(object sender, KeyboardFocusChangedEventArgs e)
    {
        var box = (TextBox)sender;
        if (box.Text != hexBefore) CommitHex(box);
        var row = Item<ByteRow>(sender);
        row.Editing = false;
        row.RestoreHex();
    }

    void HexKey(object sender, KeyEventArgs e)
    {
        var box = (TextBox)sender;
        if (e.Key == Key.Enter) CommitHex(box);
        else if (e.Key == Key.Escape) box.Text = hexBefore;
        else return;
        hexBefore = box.Text;
        box.SelectAll();
        e.Handled = true;
    }

    void CommitHex(TextBox box)
    {
        if (byte.TryParse(box.Text.Trim(), NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture, out byte value))
            Force(Item<ByteRow>(box), value);
        else Message.Text = "HEX は 00~FF で入力してください";
    }

    void TypeChanged(object sender, SelectionChangedEventArgs e)
    {
        if (TypeBox.SelectedIndex < 0) return;
        int before = Math.Max(0, OffsetBox.SelectedIndex);
        OffsetBox.ItemsSource = Enumerable.Range(0, 17 - Types[TypeBox.SelectedIndex].Size).ToArray();
        OffsetBox.SelectedIndex = Math.Min(before, OffsetBox.Items.Count - 1);
    }

    void ValueKey(object sender, KeyEventArgs e) { if (e.Key == Key.Enter) WriteTyped(); }
    void WriteClick(object sender, RoutedEventArgs e) => WriteTyped();

    void WriteTyped()
    {
        if (link == null) return;
        byte[]? data = Encode(TypeBox.SelectedIndex, ValueBox.Text.Trim());
        if (data == null)
        {
            Message.Text = "値が型の範囲に合いません";
            return;
        }
        int at = OffsetBox.SelectedIndex;
        link.Force(at, data);
        Message.Text = data.Length == 1 ? $"バイト {at} を固定しました" : $"バイト {at}~{at + data.Length - 1} を固定しました";
    }

    static byte[]? Encode(int kind, string text)
    {
        var c = CultureInfo.InvariantCulture;
        const NumberStyles n = NumberStyles.AllowLeadingSign;
        byte[] data = new byte[4];
        switch (kind)
        {
            case 0: return byte.TryParse(text, n, c, out byte b) ? [b] : null;
            case 1: if (!ushort.TryParse(text, n, c, out ushort u)) return null; BinaryPrimitives.WriteUInt16LittleEndian(data, u); return data[..2];
            case 2: if (!short.TryParse(text, n, c, out short s)) return null; BinaryPrimitives.WriteInt16LittleEndian(data, s); return data[..2];
            case 3: if (!uint.TryParse(text, n, c, out uint ud)) return null; BinaryPrimitives.WriteUInt32LittleEndian(data, ud); return data;
            case 4: if (!int.TryParse(text, n, c, out int d)) return null; BinaryPrimitives.WriteInt32LittleEndian(data, d); return data;
            default:
                if (!float.TryParse(text, NumberStyles.Float, c, out float f) || !float.IsFinite(f)) return null;
                BinaryPrimitives.WriteSingleLittleEndian(data, f);
                return data;
        }
    }
}
