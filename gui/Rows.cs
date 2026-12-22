using System.ComponentModel;

abstract class Observable : INotifyPropertyChanged
{
    public event PropertyChangedEventHandler? PropertyChanged;
    protected void Changed(string? name = null) => PropertyChanged?.Invoke(this, new PropertyChangedEventArgs(name));
}

sealed class BitCell(ByteRow row, int bit) : Observable
{
    public ByteRow Row => row;
    public int Bit => bit;
    public bool On => (row.Value >> bit & 1) != 0;
    public string Name => $"バイト {row.Index} ビット {bit}: {(On ? 1 : 0)}";
    public void Refresh() => Changed();
}

sealed class ByteRow : Observable
{
    public ByteRow(int index)
    {
        Index = index;
        Bits = [.. Enumerable.Range(0, 8).Select(i => new BitCell(this, 7 - i))];
    }

    public int Index { get; }
    public BitCell[] Bits { get; }
    public byte Value { get; private set; }
    public bool Forced { get; private set; }
    public bool Editing { get; set; } // Keeps updates from replacing text being typed.
    public string Hex => Value.ToString("X2");
    public string HexName => $"バイト {Index} HEX";
    public string ModeName => $"バイト {Index} {(Forced ? "固定中" : "自動")}";

    public void Update(byte value, bool forced)
    {
        if (Forced != forced)
        {
            Forced = forced;
            Changed(nameof(Forced));
            Changed(nameof(ModeName));
        }
        if (Value == value) return;
        int difference = Value ^ value;
        Value = value;
        Changed(nameof(Value));
        if (!Editing) Changed(nameof(Hex));
        foreach (var bit in Bits) if ((difference >> bit.Bit & 1) != 0) bit.Refresh();
    }

    public void RestoreHex() => Changed(nameof(Hex));
}

sealed class RowGroup(string title, IEnumerable<ByteRow> rows, Func<byte[], string> describe) : Observable
{
    public string Title => title;
    public ByteRow[] Rows { get; } = [.. rows];
    public string Detail { get; private set; } = "";

    public void Update(byte[] inputs)
    {
        string detail = describe(inputs);
        if (detail == Detail) return;
        Detail = detail;
        Changed(nameof(Detail));
    }
}
