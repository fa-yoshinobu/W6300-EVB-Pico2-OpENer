# 動作確認の手順

結果の記録は [test-results.md](test-results.md) にあります。コマンドはリポジトリのルートで実行します。

## 準備

```sh
python -m pip install -r pc/requirements.txt
dotnet build pc
```

.NET 10 では、ライブラリ EEIP が古い .NET 向けのため警告 NU1701 が出ます。

## 実機

1. **接続**: ログに `OpENer ready` が出て、`ping <ボードの IP>` に応答することを確認します。
2. **機器情報**: 製品名 `W6300 Virtual IO` が表示されます。

   ```sh
   python pc/explicit.py <ボードの IP> --identity-only
   ```

3. **読み書き**: 出力に書いた `0123456789abcdef` が入力に戻ります。PLC を接続していない状態で行ってください。

   ```sh
   python pc/explicit.py <ボードの IP> --write
   ```

4. **周期通信**: 30 秒間、折り返し値が 1 ずつ増え、LED が 1 秒ごとに切り替わります。

   ```sh
   dotnet run --project pc -- <ボードの IP> 30 owner
   ```

   引数は `<IP> [秒数] [owner|multicast|input|listen] [周期 ms]` です。`input` と `multicast` は、このプログラムでは正常に動かないことがあります。[記録](test-results.md)を参照してください。

5. **切断と復帰**: 手順 4 の途中でプログラムを強制終了します。GUI の履歴に「I/O 接続のタイムアウト」が出て、再実行で復帰することを確認します。
6. **連続運転**: 手順 4 の秒数を 3600 にします。ログに 1 分ごとに出る `libc heap` が減り続けないことを確認します。

Wireshark の表示フィルタは `arp || icmp || igmp || tcp.port == 44818 || udp.port == 44818 || udp.port == 2222` です。

### Ethernet だけの診断

通信できないときに、EtherNet/IP を外して確認します。`config/network-only.conf` でビルドし、ping に応答することと、次のコマンドでログに `Probe received` が出ることを確認します。

```sh
python pc/multicast.py <PC の IP>
```

## ボードなしで行うテスト

MinGW-w64 の GCC、CMake、Python を使います。

```powershell
python tests/check_eds.py
gcc -std=c11 -Isrc tests/virtual.c src/virtual_io.c -o build-virtual.exe
./build-virtual.exe
```

PC 上で OpENer を動かし、別のターミナルから通信します。止めるときは Ctrl+C を押します。

```powershell
./tests/host.ps1
./build-host/adapter.exe
```

```powershell
python pc/explicit.py 127.0.0.2 --write
python tests/cyclic.py
```

PIO SPI とタイマ切り替えのテスト方法は[記録](test-results.md)にあります。
