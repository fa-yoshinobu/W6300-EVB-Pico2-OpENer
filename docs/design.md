# 内部のしくみ

## 構成

```text
PLC / スキャナ
    │ Ethernet
W6300 (MAC/PHY) ── SPI (PIO) ── RP2350A
                                   │
                  Zephyr のネットワーク (IPv4 / TCP / UDP / IGMP)
                                   │ BSD ソケット
                        OpENer (EtherNet/IP、10 ms タイマ)
                                   │ io_hal.h
                              仮想 I/O ── 折り返し・カウンタ・温度・稼働時間・LED
                                   │
                    USB COM 2 ── GUI      USB COM 1 ── ログ
```

| ファイル (`src/`) | 役割 |
|---|---|
| `main.c` | 起動、IP 設定、OpENer のループ |
| `application.c` | Assembly と接続の登録、OpENer からの通知 |
| `virtual_io.c` | 入力データの作成、GUI による値の固定 |
| `io_platform.c` | LED、温度、ログなど基板に依存する処理 |
| `usb_io.c` | GUI との通信 |
| `usb_device.c` | 2 つの COM ポートの初期化 |
| `eip_status.c` | 接続状態とエラー履歴の収集 |
| `tcp_guard.c` | 異常な TCP 接続から周期通信を守る |
| `port.c`、`zephyr_socket_compat.h` | OpENer と Zephyr の違いの吸収 |
| `w6300_*` | W6300 用の PIO SPI ドライバ |

## Zephyr を選んだ理由

Zephyr v4.5.1 には、このボードの定義と W6300 の Ethernet ドライバが含まれます。W6300 のソケット 0 は Ethernet フレームの転送 (MACRAW) だけに使い、OpENer が使う多数のソケットは Zephyr が管理します。Pico SDK と lwIP を使う方法では、W6300 用のネットワークドライバを自作する必要がありました。

W6300 の宛先 MAC フィルタは外し、マルチキャストの受信先は Zephyr が判断します。MAC アドレスとシリアル番号は、RP2350 のチップ ID から作ります。

資料: [Zephyr のボード資料](https://docs.zephyrproject.org/latest/boards/wiznet/w6300_evb_pico2/doc/index.html) · [ドライバ](https://github.com/zephyrproject-rtos/zephyr/blob/v4.5.1/drivers/ethernet/wiznet/eth_w6300.c) · [WIZnet のボード資料](https://docs.wiznet.io/Product/Chip/Ethernet/W6300/w6300-evb-pico2)

## ハードウェア

- GPIO15〜22 は W6300、GPIO25 はオンボード LED です。
- Flash は 2 MB、温度の計算に Cortex-M33 の単精度 FPU を使います。

### PIO SPI

PIO0 のステートマシンを 1 つ使います。命令はどの方式でも QD0 の 1 線で送ります。

| 方式 | アドレス・データの線数 | ダミークロック |
|---|---:|---:|
| Single | 1 | 8 |
| Dual | 2 | 4 |
| Quad | 4 | 2 |

Single の読み出しは QD1 を使います。Dual と Quad は、ダミー区間の前に共有のデータ線を入力に切り替えます。1 回の転送中は CS を保ち、エラー時は CS を解除します。[W6300 データシート §5.1.1](https://docs.wiznet.io/assets/files/W6300_DS_V102E-1d6cfcc8dbe24107e15184b989b9428a.pdf#page=74)

## Zephyr との違いへの対応

- I/O 接続ごとに UDP 2222 番のソケットを開くため、`SO_REUSEPORT` を設定します。Linux と違い、Zephyr では `SO_REUSEADDR` だけでは 2 本目を開けません。
- 接続状態の収集では、OpENer の関数をリンク時に差し替えます (`--wrap`)。`upstream/OpENer` は変更しません。
- 受信バッファが足りないとき、W6300 のドライバは空くまで待ち、その間は送信完了も処理しません。OpENer と互いに待ち合って通信が止まるため、待ち時間を 2 ms に縮め、バッファを増やしています (`prj.conf`)。
- IP アドレスが変わると、再起動してソケットを開き直します。

## タイムアウトした接続の解放

OpENer は、タイムアウトした I/O 接続を元の相手のために残します。そのままでは、PLC を交換したときに新しい PLC が 0x0106 で拒否され続けます。そこで `application.c` が、タイムアウトした接続をすぐに解放します。

## Identity の状態

OpENer は、出力データを受けたときだけ状態を RUN または IDLE にします。そのままでは、接続が終わった後も RUN と答え続けます。そこで `application.c` が、Owner のいない間の状態を設定します。

| 接続 | 状態 (属性 5 のビット 4～7) |
|---|---|
| Owner あり | 6 (RUN) または 7 (IDLE)。OpENer が設定 |
| Input Only、Listen Only だけ | 7 |
| なし | 3 |
| タイムアウトの後、次の接続まで | 2 |

## 異常な TCP 接続への対策

OpENer は 1 つのスレッドで動くので、TCP の処理が止まると周期通信も止まります。そこで `tcp_guard.c` が、OpENer と TCP ソケットの間で次の制限をかけます。

| 相手の動作 | 対策 |
|---|---|
| 同時に 13 本以上接続する | 13 本目からはすぐ閉じる |
| メッセージを途中まで送って止まる | 20 ms 待って閉じる |
| 応答を受け取らない | 20 ms 待って閉じる |
| 接続したまま 10 秒間、セッションを登録しない | 閉じる |

制限で閉じるときは RST を送ります。通常の切断では、相手が閉じるまでメモリが空かないためです。

回復できないエラーが起きたときは、ボードが自動で再起動します。起動時にイーサネットを初期化できなかった場合は再起動しません。

## I/O を追加する

[src/io_hal.h](../src/io_hal.h) の 4 つの関数を別の C ファイルに実装し、ビルド時に指定します。

```sh
west build -b w6300_evb_pico2/rp2350a/m33_0 -- -DW6300_IO_BACKEND=src/board_io.c
```

- 関数は OpENer の処理の中から呼ばれます。時間のかかる転送は別スレッドで行ってください。
- データは関数の中でコピーし、ポインタを保持しないでください。
- 切断、タイムアウト、IDLE のときの出力は、追加する側で決めてください。
- GUI は仮想 I/O 専用です。差し替えると使えません。
