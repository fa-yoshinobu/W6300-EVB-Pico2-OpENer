using System.IO;
using System.IO.Ports;
using Microsoft.Win32;

/// <summary>Finds supported boards without opening other serial devices.</summary>
static class BoardPorts
{
    const string Usb = @"SYSTEM\CurrentControlSet\Enum\USB";
    // The W6300 board has its own USB ID. Interface 2 is the port in src/usb_io.c.
    const string OwnInterface = "VID_2FE3&PID_0004&MI_02";
    // Other boards use a generic USB serial chip, so remember the one the user chose.
    static readonly string Remembered = Path.Combine(
        Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "OpENerVirtualIO", "device.txt");

    public static string[] All() => [.. SerialPort.GetPortNames().Distinct().Order()];

    public static string? Find()
    {
        var present = Present();
        foreach (var (id, name) in present) if (id.StartsWith(OwnInterface, StringComparison.OrdinalIgnoreCase)) return name;
        try
        {
            string wanted = File.ReadAllText(Remembered).Trim();
            return present.FirstOrDefault(p => p.Id.Equals(wanted, StringComparison.OrdinalIgnoreCase)).Name;
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { return null; }
    }

    /// <summary>On a USB serial chip DTR and RTS usually drive the reset and boot pins.</summary>
    public static bool HasOwnUsb(string name) =>
        Present().Any(p => p.Name == name && p.Id.StartsWith(OwnInterface, StringComparison.OrdinalIgnoreCase));

    public static void Remember(string name)
    {
        string? id = Present().FirstOrDefault(p => p.Name == name).Id;
        if (id == null || id.StartsWith(OwnInterface, StringComparison.OrdinalIgnoreCase)) return;
        try
        {
            Directory.CreateDirectory(Path.GetDirectoryName(Remembered)!);
            File.WriteAllText(Remembered, id);
        }
        catch (Exception e) when (e is IOException or UnauthorizedAccessException) { }
    }

    static List<(string Id, string Name)> Present()
    {
        List<(string, string)> found = [];
        var names = SerialPort.GetPortNames();
        using var root = Registry.LocalMachine.OpenSubKey(Usb);
        foreach (string type in root?.GetSubKeyNames() ?? [])
        {
            using var typeKey = root!.OpenSubKey(type);
            foreach (string instance in typeKey?.GetSubKeyNames() ?? [])
            {
                using var device = typeKey!.OpenSubKey(instance);
                using var parameters = device?.OpenSubKey("Device Parameters");
                if (parameters?.GetValue("PortName") is string name && names.Contains(name) &&
                    device!.GetValue("Service") is string service && IsAttached(service, type + "\\" + instance))
                    found.Add((type + "\\" + instance, name));
            }
        }
        return found;
    }

    // The registry keeps devices that were unplugged. The driver lists the attached ones.
    static bool IsAttached(string service, string id)
    {
        using var key = Registry.LocalMachine.OpenSubKey(@"SYSTEM\CurrentControlSet\Services\" + service + @"\Enum");
        return key?.GetValueNames().Any(n => key.GetValue(n) is string s && s.Equals("USB\\" + id, StringComparison.OrdinalIgnoreCase)) ?? false;
    }
}
