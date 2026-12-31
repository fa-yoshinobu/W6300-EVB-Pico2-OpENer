# W6300-EVB-Pico2-OpENer

WIZnet W6300-EVB-Pico2 を EtherNet/IP™ アダプタ (PLC から見た I/O 機器) として動かす実験用ソフトです。外付け部品なしで、PLC やスキャナとの周期通信を試せます。

![GUI の I/O 画面](docs/images/gui-io.png)

- PLC と入力 16 バイト、出力 8 バイトを周期通信します。
- Exclusive Owner、Input Only、Listen Only の接続に対応します。
- Windows の GUI から USB 経由で入力値を変え、出力値と通信状態を確認できます。

同じ機能の [ESP32-P4-ETH 版](https://github.com/fa-yoshinobu/ESP32-P4-ETH-OpENer) もあります。GUI は共通です。

> [!WARNING]
> 学習・実験用です。ODVA 認証は受けていません。Vendor ID 65535 は仮の値です。実設備から切り離した LAN で使用してください。

## 用意するもの

- W6300-EVB-Pico2、USB ケーブル、LAN ケーブル
- Windows PC (GUI とテストプログラムに .NET 10 SDK、ビルドに Python 3.12 以上)

## 始め方

1. [ビルド手順](docs/build.md)の準備をして、`build.bat` をダブルクリックします。IP アドレスを固定する場合は `build-static.bat` を使います。できた `zephyr.uf2` をボードに[書き込みます](docs/build.md#書き込み)。
2. ボードと PC を LAN でつなぎ、`ping <ボードの IP>` に応答することを確認します。IP アドレスは USB のログに出ます。
3. `build-gui.bat` をダブルクリックし、できた `gui/bin/Release/net10.0-windows/OpENerVirtualIO.exe` を起動します。ボードを USB でつなぐと自動で接続します。

4. PLC がなくても、PC から周期通信を試せます。1 秒ごとに基板の LED が切り替わります。

   ```sh
   dotnet run --project pc -- <ボードの IP> 30 owner
   ```

5. PLC とつなぐときは [PLC の設定](docs/plc-setup.md)を参照してください。

## GUI の画面

I/O タブ (上の画像) では、入力値の変更と出力値の表示ができます。EIP ステータスタブでは、接続ごとの周期、実測の送受信回数、エラーの履歴を確認できます。

![GUI の EIP ステータス画面](docs/images/gui-status.png)

## 文書

| 知りたいこと | 文書 |
|---|---|
| ビルド、書き込み、設定の変更 | [docs/build.md](docs/build.md) |
| GUI の使い方、エラー表示の見方 | [docs/gui.md](docs/gui.md) |
| PLC の設定値、EDS、データの並び | [docs/plc-setup.md](docs/plc-setup.md) |
| 内部のしくみ、I/O の追加方法 | [docs/design.md](docs/design.md) |
| 動作確認の手順 | [docs/testing.md](docs/testing.md) |
| 確認済みの内容と未確認の内容 | [docs/test-results.md](docs/test-results.md) |

## フォルダ構成

| 場所 | 内容 |
|---|---|
| `src/` | ファームウェア |
| `config/` | ビルド時に選ぶ設定 (固定 IP、SPI の方式、タイマ) |
| `eds/` | PLC の設定ツールに登録する EDS ファイル |
| `gui/` | Windows の GUI (ESP32-P4-ETH 版と共通) |
| `pc/` | PC から通信するテストプログラム |
| `tests/` | ボードなしで行う PC 上のテスト |
| `docs/` | 文書 |
| `cmake/`、`dts/` | ビルド用の部品 |
| `upstream/OpENer/` | EtherNet/IP スタック [OpENer](https://github.com/EIPStackGroup/OpENer) (変更なし) |
| `notices/` | 使用しているソフトのライセンス |

ルートにあるビルド用の BAT は次のとおりです。どれもボードには書き込みません。

| BAT | 作るもの |
|---|---|
| `build.bat` | ファームウェア (DHCP) |
| `build-static.bat` | ファームウェア (固定 IP。アドレスは実行時に入力) |
| `build-gui.bat` | Windows の GUI |

ルートの `prj.conf`、`app.overlay`、`Kconfig`、`west.yml` は Zephyr が読む設定です。

## ライセンス

自作部分は [BSD-2-Clause](LICENSE) です。[OpENer](notices/OpENer-license.txt)、[Zephyr (Apache-2.0)](notices/Zephyr-LICENSE)、[Pico SDK](notices/Pico-SDK-LICENSE)、[CMSIS 6](notices/CMSIS-6-LICENSE) のライセンスを同梱しています。製品への実装や商標の使用については、[ODVA](https://www.odva.org/) の Terms of Usage Agreement を確認してください。

EtherNet/IP™ is a trademark of ODVA, Inc.
