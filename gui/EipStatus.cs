using System.Globalization;

record EipConnection(int Type, int State, int TransportClass, bool Multicast, string Ip, int Vendor, uint OriginatorSerial, int Serial,
    int ConsumedInstance, int ProducedInstance, uint OToTId, uint TToOId, uint OToTRpi, uint TToORpi, int Multiplier,
    uint WatchdogMs, uint Received, uint Sent)
{
    public bool IsIo => Type is >= 1 and <= 4;
    public uint TimeoutMs => (uint)((ulong)OToTRpi * (4UL << Multiplier) / 1000);

    public static EipConnection Parse(string line)
    {
        string[] f = Fields.Split(line, "C", 19);
        return new(Fields.Int(f[1]), Fields.Int(f[2]), Fields.Int(f[3]), f[4] == "1", f[5], Fields.Int(f[6]), Fields.Hex(f[7]), (int)Fields.Hex(f[8]),
            Fields.Int(f[9]), Fields.Int(f[10]), Fields.Hex(f[11]), Fields.Hex(f[12]), Fields.UInt(f[13]), Fields.UInt(f[14]), Fields.Int(f[15]),
            Fields.UInt(f[16]), Fields.UInt(f[17]), Fields.UInt(f[18]));
    }
}

record EipEvent(uint Number, uint TimeMs, int Kind, int Service, int ClassId, int General, int Extended, string Ip)
{
    public static EipEvent Parse(string line)
    {
        string[] f = Fields.Split(line, "L", 9);
        return new(Fields.UInt(f[1]), Fields.UInt(f[2]), Fields.Int(f[3]), (int)Fields.Hex(f[4]), Fields.Int(f[5]), (int)Fields.Hex(f[6]), (int)Fields.Hex(f[7]), f[8]);
    }
}

record EipStatus(uint TimeMs, int Identity, int State, uint? RunIdle, int Sessions, int ConnectionCount, uint Requests, uint Errors,
    uint Opens, uint OpenFailures, uint Closes, uint Timeouts, uint LastEvent)
{
    public List<EipConnection> Connections { get; } = [];
    public List<EipEvent> NewEvents { get; } = [];

    public static EipStatus Parse(string line)
    {
        string[] f = Fields.Split(line, "N", 14);
        return new(Fields.UInt(f[1]), (int)Fields.Hex(f[2]), Fields.Int(f[3]), f[4] == "-" ? null : Fields.Hex(f[4]), Fields.Int(f[5]), Fields.Int(f[6]),
            Fields.UInt(f[7]), Fields.UInt(f[8]), Fields.UInt(f[9]), Fields.UInt(f[10]), Fields.UInt(f[11]), Fields.UInt(f[12]), Fields.UInt(f[13]));
    }
}

static class Fields
{
    public static string[] Split(string line, string kind, int count)
    {
        string[] f = line.Split(' ');
        if (f.Length != count || f[0] != kind) throw new System.IO.IOException("ボードの応答が正しくありません: " + line);
        return f;
    }
    public static int Int(string s) => int.Parse(s, CultureInfo.InvariantCulture);
    public static uint UInt(string s) => uint.Parse(s, CultureInfo.InvariantCulture);
    public static uint Hex(string s) => uint.Parse(s, NumberStyles.AllowHexSpecifier, CultureInfo.InvariantCulture);
}

static class EipText
{
    public static string ConnectionType(int type) => type switch
    {
        0 => "Explicit (Class 3)", 1 => "I/O", 2 => "Exclusive Owner", 3 => "Input Only", 4 => "Listen Only", 5 => "ブリッジ", _ => $"不明 ({type})"
    };

    public static string ConnectionState(int state) => state switch
    {
        0 => "なし", 1 => "設定中", 2 => "ID 待ち", 3 => "確立", 4 => "タイムアウト", 5 => "削除待ち", 6 => "切断中", _ => $"不明 ({state})"
    };

    public static string IdentityExtended(int status) => (status >> 4 & 15) switch
    {
        0 => "自己診断中または不明", 1 => "ファームウェア更新中", 2 => "I/O 接続に異常あり", 3 => "I/O 接続なし", 4 => "保存設定の異常",
        5 => "重大な異常", 6 => "I/O 接続あり、RUN", 7 => "I/O 接続あり、すべて IDLE", _ => "未定義"
    };

    public static string IdentityFlags(int status)
    {
        List<string> flags = [];
        if ((status & 0x0001) != 0) flags.Add("占有中");
        if ((status & 0x0004) != 0) flags.Add("設定変更あり");
        if ((status & 0x0100) != 0) flags.Add("軽微・復旧可能な異常");
        if ((status & 0x0200) != 0) flags.Add("軽微・復旧不可の異常");
        if ((status & 0x0400) != 0) flags.Add("重大・復旧可能な異常");
        if ((status & 0x0800) != 0) flags.Add("重大・復旧不可の異常");
        return flags.Count == 0 ? "フラグなし" : string.Join("、", flags);
    }

    public static string DeviceState(int state) => state switch
    {
        0 => "未設定 (0)", 1 => "自己診断中", 2 => "待機中", 3 => "動作中", 4 => "復旧可能な異常", 5 => "復旧不可の異常", 255 => "既定値 (255)", _ => $"不明 ({state})"
    };

    public static string Service(int service) => service switch
    {
        0x01 => "Get Attributes All", 0x02 => "Set Attributes All", 0x03 => "Get Attribute List", 0x05 => "Reset", 0x0E => "Get Attribute Single",
        0x10 => "Set Attribute Single", 0x4E => "Forward Close", 0x52 => "Unconnected Send", 0x54 => "Forward Open", 0x5B => "Large Forward Open",
        _ => $"サービス 0x{service:X2}"
    };

    public static string General(int code) => code switch
    {
        0x00 => "成功", 0x01 => "接続の失敗", 0x02 => "リソース不足", 0x03 => "パラメータ値が不正", 0x04 => "パスのセグメントが不正", 0x05 => "指定先のオブジェクトなし",
        0x06 => "データが一部のみ", 0x07 => "接続が失われた", 0x08 => "未対応のサービス", 0x09 => "属性値が不正", 0x0C => "今の状態では実行不可", 0x0E => "属性は書き込み不可",
        0x0F => "権限なし", 0x10 => "装置の状態が不適合", 0x11 => "応答が大きすぎる", 0x13 => "データ不足", 0x14 => "未対応の属性", 0x15 => "データが長すぎる",
        0x16 => "オブジェクトなし", 0x1A => "要求が大きすぎる", 0x1B => "応答が大きすぎる", 0x20 => "パラメータが不正", 0x26 => "パス長が不正", _ => "その他のエラー"
    };

    public static string Extended(int code) => code switch
    {
        0x0100 => "接続が使用中、または Forward Open の重複", 0x0103 => "トランスポートクラス/トリガが未対応", 0x0106 => "占有の競合 (別の Owner が接続中)", 0x0107 => "対象の接続なし",
        0x0108 => "接続パラメータが不正", 0x0109 => "接続サイズが不正", 0x0110 => "接続先が未設定", 0x0111 => "RPI が未対応", 0x0112 => "RPI が範囲外", 0x0113 => "接続数の上限",
        0x0114 => "Vendor ID または Product Code の不一致", 0x0115 => "Device Type の不一致", 0x0116 => "リビジョンの不一致", 0x0117 => "アプリケーションパスが不正",
        0x0119 => "Listen Only の前提となる接続なし", 0x011A => "オブジェクトの接続数の上限", 0x011B => "生成禁止時間が RPI より長い", 0x011C => "トランスポートクラスが未対応",
        0x011D => "トリガが未対応", 0x011E => "方向が未対応", 0x011F => "O→T の固定/可変長が不正", 0x0120 => "T→O の固定/可変長が不正", 0x0121 => "O→T の優先度が不正",
        0x0122 => "T→O の優先度が不正", 0x0123 => "O→T の接続種別が不正", 0x0124 => "T→O の接続種別が不正", 0x0125 => "O→T の冗長 Owner 指定が不正", 0x0126 => "Config サイズが不正",
        0x0127 => "O→T サイズの不一致", 0x0128 => "T→O サイズの不一致", 0x0129 => "Config のパスが不正", 0x012A => "O→T のパスが不正", 0x012B => "T→O のパスが不正",
        0x0132 => "Null Forward Open が未対応", 0x0203 => "接続のタイムアウト", 0x0204 => "要求のタイムアウト", 0x0311 => "ポートなし", 0x0312 => "リンクアドレスが不正",
        0x0315 => "パスのセグメント種別が不正", 0x0316 => "Forward Close のパスの不一致", _ => "説明なし"
    };
}
