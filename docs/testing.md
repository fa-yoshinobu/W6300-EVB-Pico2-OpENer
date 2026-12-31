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

### 異常な接続への耐性

周期通信を続けながら、異常な接続を順に行います。Python だけで動きます。PLC は外してください。

```sh
python tests/robustness.py <ボードの IP> <PC の IP>
```

すべて `OK` になり、最後に `PASS` と出ることを確認します。約 1 分かかります。

### 機器の状態の表示

接続、RUN、IDLE、終了、タイムアウトに合わせて、Identity の状態が変わることを確認します。PLC は外してください。

```sh
python tests/identity_status.py <ボードの IP> <PC の IP>
```

すべて `OK` になり、最後に `PASS` と出ることを確認します。約 5 秒かかります。同じ PC で動かしたアダプタに対しては、2 本目の接続を開くところで失敗します。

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

- 周期試験は、最初の接続の UDP だけを止めてタイムアウトさせ、別の機器として新しいセッションで接続します。アダプタの表示に `ready timeout` と `ready connected` が出ることも確認してください。
- 同じ PC で `dotnet run --project pc -- 127.0.0.2 4 owner` を続けて実行すると、受信が 0 回になることがあります。
- 温度は 25.0 ℃の固定値です。Zephyr のドライバと RP2350 の周辺機器は、実機で確認します。

### PIO SPI

`$pio` に west ワークスペース内の Pico SDK ヘッダのパスを設定します。

```powershell
$pio = "../modules/hal/rpi_pico/src/rp2_common/hardware_pio/include"
gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/w6300_frame.c src/w6300_frame.c -o build-w6300-frame.exe
./build-w6300-frame.exe
gcc -std=c11 -Wall -Wextra -Werror -Isrc -Itests/host-sdk "-I$pio" tests/w6300_pio_program.c -o build-w6300-pio-program.exe
./build-w6300-pio-program.exe
```

### タイマ 10 ms / 1 ms

MinGW-w64、CMake、pycomm3 を準備し、リポジトリのルートから実行します。試験スクリプトが対応する PC アダプタを起動し、ローカル UDP ソケットで測定します。先に起動したホスト試験用アダプタがある場合は停止してください。

```powershell
python -m pip install -r pc/requirements.txt
./tests/host.ps1 -TickMs 10
./tests/host.ps1 -TickMs 1
python tests/rpi.py --tick-ms 10 --rpi-ms 1
python tests/rpi.py --tick-ms 1 --rpi-ms 1 --seconds 10
```

同じ 1 ms の RPI を要求して、実際の UDP 送信間隔が選択したタイマ設定に従うことを確認します。Forward Open の応答にある周期、Assembly の折り返し、シーケンス番号、受信間隔を検証します。Windows 上のループバック測定であり、実機の周期や最大ジッターは未確認です。
