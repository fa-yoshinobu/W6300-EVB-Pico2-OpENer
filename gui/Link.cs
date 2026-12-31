using System.Collections.Concurrent;
using System.IO;
using System.IO.Ports;
using System.Text.RegularExpressions;

record IoState(byte[] Inputs, byte[] Outputs, ushort Forced, int Network);

/// <summary>Talks to a board (protocol: src/usb_io.c) on a worker thread. Events are raised on that thread.</summary>
sealed partial class Link : IDisposable
{
    readonly SerialPort port;
    readonly ConcurrentQueue<string> commands = new();
    readonly CancellationTokenSource stop = new();
    public event Action<IoState>? Received;
    public event Action<string>? Failed;
    public event Action<EipStatus>? StatusReceived;
    uint lastEvent;

    /// <summary>Board name from the identification reply, such as W6300 or P4.</summary>
    public string Board { get; }

    public Link(string name)
    {
        port = new SerialPort(name, 115200) { DtrEnable = BoardPorts.HasOwnUsb(name), NewLine = "\n", WriteTimeout = 1000 };
        try
        {
            port.Open();
            port.Write("\n"); // Ends any partial line left by a previous program.
            Thread.Sleep(50);
            port.DiscardInBuffer();
            Board = Identification().Match(Ask("I")) is { Success: true } match ? match.Groups[1].Value
                : throw new IOException("対応していないファームウェアです");
        }
        catch
        {
            port.Dispose();
            throw;
        }
    }

    public void Start() => new Thread(Run) { IsBackground = true }.Start();

    public void Force(int offset, byte[] data) => commands.Enqueue($"F {offset} {Convert.ToHexString(data)}");
    public void Release(int offset, int length) => commands.Enqueue($"R {offset} {length}");

    [GeneratedRegex(@"^I (\S+)-VIO 1$")]
    private static partial Regex Identification();

    // Some boards share the port with their log, so skip lines that are not the reply.
    string Ask(string command)
    {
        for (int attempt = 0; ; attempt++)
        {
            port.DiscardInBuffer(); // A late reply to the previous command would answer this one.
            port.WriteLine(command);
            long deadline = Environment.TickCount64 + 700;
            try
            {
                while (true)
                {
                    port.ReadTimeout = (int)Math.Max(1, deadline - Environment.TickCount64);
                    string line = port.ReadLine().TrimEnd('\r');
                    if (line == "E" || IsReply(command, line)) return line;
                }
            }
            catch (TimeoutException) when (attempt == 0) { } // Every command can be repeated safely.
            catch (TimeoutException) { throw new TimeoutException("ボードから応答がありません"); }
        }
    }

    static bool IsReply(string command, string line) => command[0] switch
    {
        'I' => Identification().IsMatch(line),
        'N' => line.StartsWith("N ") && line.Split(' ').Length == 14,
        'C' => line.StartsWith("C ") && line.Split(' ').Length == 19,
        'L' => line.StartsWith(command + " ") && line.Split(' ').Length == 9,
        _ => line.StartsWith("S ") && line.Split(' ').Length == 5
    };

    void Run()
    {
        try
        {
            for (int cycle = 0; !stop.IsCancellationRequested; cycle++)
            {
                bool queued = commands.TryDequeue(out string? command);
                IoState state = Parse(Ask(command ?? "G"));
                if (!stop.IsCancellationRequested) Received?.Invoke(state);
                if (cycle % 5 == 0)
                {
                    var status = ReadStatus();
                    if (!stop.IsCancellationRequested) StatusReceived?.Invoke(status);
                }
                if (!queued) stop.Token.WaitHandle.WaitOne(100);
            }
        }
        catch (Exception e)
        {
            if (!stop.IsCancellationRequested) Failed?.Invoke(e.Message);
        }
        finally
        {
            try { port.Dispose(); } catch (IOException) { }
        }
    }

    EipStatus ReadStatus()
    {
        string line = Ask("N");
        if (line == "E") throw new IOException("ボードのファームウェアが EIP ステータスに対応していません");
        var status = EipStatus.Parse(line);
        for (int i = 0; i < status.ConnectionCount; i++) status.Connections.Add(EipConnection.Parse(Ask("C " + i)));
        if (status.LastEvent < lastEvent) lastEvent = 0; // The board restarted.
        // The board keeps the last 32 events.
        for (uint n = Math.Max(lastEvent + 1, status.LastEvent > 31 ? status.LastEvent - 31 : 1); n <= status.LastEvent; n++)
        {
            string reply = Ask("L " + n);
            if (reply != "E") status.NewEvents.Add(EipEvent.Parse(reply));
        }
        lastEvent = status.LastEvent;
        return status;
    }

    static IoState Parse(string line)
    {
        string[] f = line.Split(' ');
        if (f.Length != 5 || f[0] != "S" || f[1].Length != 32 || f[2].Length != 16)
            throw new IOException("ボードの応答が正しくありません: " + line);
        return new IoState(Convert.FromHexString(f[1]), Convert.FromHexString(f[2]),
            Convert.ToUInt16(f[3], 16), int.Parse(f[4]));
    }

    public void Dispose() => stop.Cancel();
}
