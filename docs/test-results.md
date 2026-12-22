# 検証記録

新しい結果を先に載せています。手順は [testing.md](testing.md) を参照してください。

## 実機確認 (2026-12-22)

W6300-EVB-Pico2 と PC を直結し、固定 IP、OpENer タイマ 10 ms で確認しました。修正版 GPIO SPI は、Zephyr v4.5.1 の `spi_bitbang.c` に排他制御を加えた試験用ビルドです。この変更はリポジトリに含みません。GPIO SPI (診断機能付き)・修正版・PIO Single の 3 構成には、試験用の診断コードを加えました。

| 項目 | GPIO SPI | GPIO SPI (診断機能付き) | 修正版 GPIO SPI | PIO Single |
|---|---|---|---|---|
| `explicit.py --write` の繰り返し | 2 回とも途中で停止 | 3 回成功後に停止 | 55 回中 55 回成功 | 47 回中 47 回成功 |
| EEIP.NET Owner、RPI 20 ms | 未実施 | 未実施 | 30 秒成功 | 20 秒成功 |
| LED の切り替わり | 未確認 | 未確認 | 目視で確認 | 未確認 |
| ping | 9 ms | 応答あり、時間は未測定 | 10 ms | 2~6 ms |

停止すると ping とシリアルの両方が応答しなくなり、電源の入れ直しが必要でした。排他制御の追加で再現しなくなったため、SPI 転送の競合が原因と判断しています。停止した瞬間の状態は記録できていません。

既定を PIO Single に変更した版 (診断コードなし、Arm GNU 15.2.1) でも、`explicit.py --write` は 46 回中 46 回、EEIP.NET の周期通信は 30 秒成功しました。

USB の GUI と EIP ステータスを追加した版では、次を確認しました。

| 項目 | 結果 |
|---|---|
| 入力の固定 | GUI で固定した値を Explicit と周期通信の両方で受信 |
| 3 種類の同時接続 | マルチキャストの Owner、Input Only、Listen Only を 1 台の PC から同時に開き、6 秒間で各 301 回受信、欠落 0 |
| 生成元の切断 | Owner の切断後は Input Only が送信を継続。Input Only も切断すると Listen Only が終了 |
| エラー履歴 | 0x0106、0x0119、0x0127 と、Explicit のエラー 0x05、0x14 を表示 |
| 強制終了 | Owner のプロセスを強制終了し、タイムアウトの記録と再接続に成功 |
| GUI 接続中の `explicit.py --write` | 120 回中 120 回成功 |

以前の版は `SO_REUSEPORT` を設定していなかったため、I/O 接続を同時に 1 本しか開けませんでした。EEIP.NET の `input` はサイズ不一致 (0x0127) で拒否され、`multicast` は途中で終了しました。上記の Input Only、Listen Only、マルチキャストは Python で確認しています。

ESP32-P4-ETH と共通にした GUI でも、自動接続、入力の固定、3 種類の同時接続の表示を確認しました。LAN ケーブルなしで起動し、後から接続した場合も通信を開始しました。

### 30 分連続運転 (2026-12-23)

PIO Single、OpENer タイマ 10 ms、RPI 10 ms の Owner で、PC と直結して 30 分間通信しました。出力値を毎回変え、別の接続で 1 秒ごとに Explicit の読み出しを、USB で約 0.5 秒ごとに GUI 用の要求を行いました。間隔は PC のプログラムで測ったため、PC 側の遅れを含みます。

| 項目 | 結果 |
|---|---|
| ボード → PC の受信 | 175,910 回、欠落 0、順序の入れ替わり 0 |
| 受信間隔 | 平均 10.23 ms、最大 22.58 ms。15 ms 超は 445 回、25 ms 超は 0 回 |
| 折り返し値 | 異常 0 |
| Explicit 読み出し | 1,773 回、エラー 0、最大 10.50 ms |
| GUI 用の要求 | 3,493 回すべてに応答 |
| libc ヒープ | 空き 26,508 B、最大使用量 5,672 B のまま変化なし |
| タイムアウト、再起動 | なし |

PIO Dual／Quad、1 ms タイマ、別の PC や PLC からの接続、1 時間以上の連続運転、SPI の実波形は実機では未確認です。

## PC 上の試験 (初版)

OpENer は fb90c9918081c184b1876ce0c893168cf8b5653c。PC 試験ではプロジェクトの仮想 I/O と OpENer を Windows 上のループバックで動かしました。温度は 25.0 ℃の固定値です。

| 項目 | 結果 |
|---|---|
| Cortex-M33 FPU | 温度換算のオブジェクトコードに VMUL.F32、VADD.F32、VCVT.S32.F32 を確認 |
| 仮想 I/O 単体 | エコー、長さ不正、変化ログ、負温度、センサ異常、カウンタと秒数の折り返しを確認 |
| EDS 照合 | Identity、Assembly サイズ、各接続パスがソースと一致。スキャナへのインポート未実施 |
| List Identity / Explicit | W6300 Virtual IO、Product Code 2。接続型・非接続型の Vendor ID 65535 と 8 バイトの折り返しに成功 |
| EEIP.NET | Owner で 4 回連続してエコーが一致。カウンタは 57、112、165、219。同じ PC 上でテストを連続実行した別の回は受信ゼロ |
| Python 周期 I/O | UDP 停止で timeout、新規セッションで再接続、通常切断後の再接続、Input Only の受信に成功 |

## 初版の RP2350 ビルド

Zephyr v4.5.1、Arm GNU 14.3.1、Cortex-M33 hard-float。下記の UF2 を生成しました。picotool は両方を RP2350 ARM Secure と認識し、UF2 のブロック番号と Flash 開始アドレスも照合しました。Arm GNU のリンカは両方で ELF の RWX セグメント警告を出しました。

| 構成 | UF2 サイズ | SHA-256 |
|---|---|---|
| DHCP、GPIO SPI | 392,192 B | `e3b84f7971d36b2a7a18ca0a006875a0896e529325640052cb1ad0762ba0ffc1` |
| 固定 IP、PIO Single SPI、2 MHz 設定 | 410,624 B | `59f6c4b2da6f2ed3ab993e34ba253cc6a034434072660258dd3beb485db50b66` |

## PC 単体で再現

Python と .NET 10 に加え、Windows の MinGW-w64 GCC を使用します。リポジトリのルートで以下を実行します。

```powershell
python -m pip install -r pc/requirements.txt
python tests/check_eds.py
gcc -std=c11 -Isrc tests/virtual.c src/virtual_io.c -o build-virtual.exe
./build-virtual.exe
./tests/host.ps1
./build-host/adapter.exe
```

別のターミナルでクライアントを順に動かします。EEIP.NET の試験は、新しいホストプロセスから始めると再現しやすくなります。

```powershell
dotnet run --project pc -- 127.0.0.2 4 owner
python pc/explicit.py 127.0.0.2 --write
python tests/cyclic.py
```

Python の周期試験は PC 内の各 IP を明示的に分けます。最初の接続だけ TCP を維持して UDP を停止し、タイムアウト後に新しい TCP セッションを確立します。ホスト側の ready timeout と ready connected を確認します。停止はホスト側の Ctrl+C で行います。

PC 試験で使うのは OpENer の MinGW ポートです。Zephyr のネットワークドライバや RP2350 の周辺機器は実機で確認します。公式 EEIP NuGet は .NET Framework 用のため .NET 10 ビルドで NU1701 が表示されます。

## PIO Single／Dual／Quad

Zephyr v4.5.1、Arm GNU 14.3.1、SCLK はいずれも 2 MHz 設定です。各モードの Kconfig 選択、UF2 ブロックの連番、Flash 開始アドレスと family ID を照合しました。picotool は 3 ファイルとも RP2350 ARM Secure と認識しました。

| PIO モード | IP 設定 | UF2 サイズ | SHA-256 |
|---|---|---|---|
| Single | 固定 IP | 407,552 B | `5c80171a28e6c68fd72e88b418b82971af65ec608e5a7ff3cd94b5f5941509b5` |
| Dual | DHCP | 413,184 B | `52af4867a997995a30a882071ae9a3f4bbeea7de74bbaa26f44bddb92150d7a1` |
| Quad | DHCP | 413,184 B | `acfff8dd41ddc9ab3bcd892245588ab353350e81e56dc3a204c99af03fbc61fd` |

PC では、Single／Dual／Quad の読み書きで命令とダミーの長さ、CS の継続、各段階で故障を模擬したときの CS 解除を検証しました。PIO 命令生成のテストでは、実際に使用する Pico SDK のエンコーダを呼び、出力・入力のビット幅、分岐先、サンプリングと SCLK のエッジ順を照合しました。

Windows の MinGW-w64 で再現する場合は、`$pio` に west ワークスペース内の Pico SDK ヘッダのパスを設定します。

```powershell
$pio = "../modules/hal/rpi_pico/src/rp2_common/hardware_pio/include"
gcc -std=c11 -Wall -Wextra -Werror -Isrc tests/w6300_frame.c src/w6300_frame.c -o build-w6300-frame.exe
./build-w6300-frame.exe
gcc -std=c11 -Wall -Wextra -Werror -Isrc -Itests/host-sdk "-I$pio" tests/w6300_pio_program.c -o build-w6300-pio-program.exe
./build-w6300-pio-program.exe
```

既定の GPIO SPI・DHCP 版も再ビルドし、初版 UF2 と SHA-256 が一致しました。

PIO の実波形、W6300 の CIDR 読み出し、リンク・通信と長時間運転は未確認です。

## 10 ms／1 ms の周期試験

MinGW-w64、CMake、pycomm3 を準備し、リポジトリのルートから実行します。試験スクリプトが対応する PC アダプタを起動し、ローカル UDP ソケットで測定します。先に起動したホスト試験用アダプタがある場合は停止してください。

```powershell
python -m pip install -r pc/requirements.txt
./tests/host.ps1 -TickMs 10
./tests/host.ps1 -TickMs 1
python tests/rpi.py --tick-ms 10 --rpi-ms 1
python tests/rpi.py --tick-ms 1 --rpi-ms 1 --seconds 10
```

同じ 1 ms の RPI を要求して、実際の UDP 送信間隔が選択したタイマ設定に従うことを確認します。Forward Open の応答にある周期、Assembly の折り返し、シーケンス番号、受信間隔を検証します。Windows 上のループバック測定であり、実機の周期や最大ジッターは未確認です。

### 切り替えの検証結果

Zephyr v4.5.1・PIO Quadで両設定をビルドし、コンパイラが生成ヘッダを上流の設定より先に読むことと、生成 EDS の最小 RPI が 10 ms／1 ms と一致することを確認しました。

| タイマ | バイナリの SHA-256 | PC での 10 秒間の受信数 | 受信間隔の中央値 | 最大間隔 |
|---|---|---:|---:|---:|
| 10 ms | `acfff8dd41ddc9ab3bcd892245588ab353350e81e56dc3a204c99af03fbc61fd` | 993 | 10.033 ms | 14.120 ms |
| 1 ms | `cb7bb7c9f275f8cd5a66677c575d128ad63ca11123329b51afc91933f53b6cd9` | 9,255 | 1.002 ms | 11.069 ms |

両試験で要求 RPI は 1 ms、シーケンス番号の欠番はゼロでした。到着間隔の遅れにより、10 秒で受信したパケット数は公称周期から計算した数を下回る場合があります。
