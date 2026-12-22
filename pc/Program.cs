using Sres.Net.EEIP;
using System.Diagnostics;
using System.Buffers.Binary;

if (args.Length == 0) {
    Console.WriteLine("pc <IPv4> [seconds=30] [owner|multicast|input|listen] [rpi-ms=20]");
    return;
}
int seconds = args.Length > 1 ? int.Parse(args[1]) : 30;
string mode = args.Length > 2 ? args[2] : "owner";
uint rpiMs = args.Length > 3 ? uint.Parse(args[3]) : 20;
if (rpiMs is < 1 or > 1000) throw new ArgumentOutOfRangeException(nameof(rpiMs));
bool owner = mode is "owner" or "multicast";
if (!owner && mode is not ("input" or "listen")) throw new ArgumentException("mode");
var client = new EEIPClient {
    ConfigurationAssemblyInstanceID = 151,
    O_T_InstanceID = (byte)(owner ? 150 : mode == "input" ? 152 : 153),
    T_O_InstanceID = 100,
    O_T_Length = (ushort)(owner ? 8 : 0), T_O_Length = 16,
    O_T_RealTimeFormat = owner ? RealTimeFormat.Header32Bit : RealTimeFormat.Heartbeat,
    T_O_RealTimeFormat = RealTimeFormat.Modeless,
    O_T_ConnectionType = ConnectionType.Point_to_Point,
    T_O_ConnectionType = mode == "owner" ? ConnectionType.Point_to_Point : ConnectionType.Multicast,
    O_T_OwnerRedundant = false, T_O_OwnerRedundant = false,
    O_T_VariableLength = false, T_O_VariableLength = false,
    RequestedPacketRate_O_T = rpiMs * 1000, RequestedPacketRate_T_O = rpiMs * 1000
};
client.RegisterSession(args[0]);
bool opened = false;
try {
    client.ForwardOpen();
    opened = true;
    var timer = Stopwatch.StartNew();
    uint? previous = null;
    byte[] frame = new byte[16];
    for (int i = 0; i < seconds; i++) {
        byte[] expected = BitConverter.GetBytes((long)i + 1);
        if (owner) Array.Copy(expected, client.O_T_IOData, 8);
        Thread.Sleep(950);
        Array.Copy(client.T_O_IOData, frame, frame.Length);
        uint count = BinaryPrimitives.ReadUInt32LittleEndian(frame.AsSpan(8));
        short temp = BinaryPrimitives.ReadInt16LittleEndian(frame.AsSpan(12));
        ushort up = BinaryPrimitives.ReadUInt16LittleEndian(frame.AsSpan(14));
        Console.WriteLine($"{timer.Elapsed} echo={Convert.ToHexString(frame,0,8)} count={count} temp_x10={temp} up={up}");
        if (count == previous || (previous == null && count == 0) ||
            (owner && !expected.AsSpan().SequenceEqual(frame.AsSpan(0, 8))))
            throw new IOException("Missing I/O update or loopback mismatch");
        previous = count;
        Thread.Sleep(50);
    }
} finally {
    try { if (opened) client.ForwardClose(); }
    finally { client.UnRegisterSession(); }
}
