# ビルドと書き込み

## 準備

- Python 3.12 以上、Git、CMake、Ninja
- Zephyr SDK または Arm GNU Toolchain

Arm GNU Toolchain を使う場合は、環境変数 `ZEPHYR_TOOLCHAIN_VARIANT=gnuarmemb` と `GNUARMEMB_TOOLCHAIN_PATH=<インストール先>` を設定します。詳しくは [Zephyr の導入手順](https://docs.zephyrproject.org/latest/develop/getting_started/index.html)を参照してください。

Ubuntu 24.04 の apt で入る GCC 13.2 ではビルドできません。Windows では WSL を使わず、Windows 版のツールで直接ビルドするほうが高速です。

リポジトリを置く親フォルダで次を実行します。Zephyr v4.5.1 と必要なモジュールも同じ場所に入ります。

```sh
python -m pip install west
git clone --recurse-submodules https://github.com/fa-yoshinobu/W6300-EVB-Pico2-OpENer.git
west init -l W6300-EVB-Pico2-OpENer
west update
python -m pip install -r zephyr/scripts/requirements-base.txt
```

## ビルド

リポジトリのルートにある BAT をダブルクリックします。

| BAT | IP アドレス | できるファイル |
|---|---|---|
| `build.bat` | DHCP | `build/zephyr/zephyr.uf2` |
| `build-static.bat` | 固定。実行時に入力 | `build-static/zephyr/zephyr.uf2` |

固定 IP のサブネットマスクは 255.255.255.0、ゲートウェイは同じネットワークの `.1` です。変えるときは PowerShell で `build.ps1` を使います。

```powershell
.\build.ps1 -Address 192.168.250.100 -Mask 255.255.255.0 -Gateway 192.168.250.254
```

- BAT は `west` とコンパイラを PATH から探します。`D:\tools\env.ps1` があれば先に読み込みます。別のスクリプトで PATH を設定する場合は、その場所を環境変数 `OPENER_ENV` に入れてください。
- Zephyr を別の場所に置いた場合は、環境変数 `ZEPHYR_BASE` を設定してください。

BAT を使わない場合は、リポジトリのルートで次を実行します。

```sh
west build -b w6300_evb_pico2/rp2350a/m33_0
```

## 書き込み

1. ボードの BOOTSEL を押しながら USB につなぎます。
2. 表示されたドライブに、ビルドした `zephyr.uf2` をコピーします。ボードは自動で再起動します。
3. USB の COM ポートが 2 つ現れます。1 つ目がログ、2 つ目が GUI 用です。

正常に起動すると、ログに `IPv4 ready at <IP>` と `OpENer ready` が出ます。

Debug Probe を接続した場合は `west debug -r openocd` も使えます。

## 設定の変更

上の `west build` コマンドの後ろに追加します。設定ごとに `-d` で別のフォルダを指定してください。PowerShell では `-D...` をシングルクォートで囲みます。

| 目的 | 追加する指定 |
|---|---|
| 固定 IP | `-d build-fixed -- -DEXTRA_CONF_FILE=config/static.conf` |
| PIO Dual SPI | `-d build-dual -- -DEXTRA_CONF_FILE=config/dual.conf` |
| PIO Quad SPI | `-d build-quad -- -DEXTRA_CONF_FILE=config/quad.conf` |
| タイマ 1 ms (Quad と併用) | `-d build-quad-1ms -- "-DEXTRA_CONF_FILE=config/quad.conf;config/tick-1ms.conf"` |
| Ethernet だけの診断 | `-d build-net -- -DEXTRA_CONF_FILE=config/network-only.conf` |
| GPIO SPI (停止する問題あり) | `-d build-gpio -- -DW6300_GPIO_SPI=ON` |

指定なしでは DHCP、PIO Single SPI、タイマ 10 ms です。

### 固定 IP のアドレス

固定 IP だけなら `build-static.bat` が簡単です。ほかの設定と組み合わせる場合は設定ファイルを使います。`config/static.conf` は [Kconfig](../Kconfig) の既定値 192.168.10.51/24 を使います。別のアドレスにするには、次の内容のファイルを作り、`-DEXTRA_CONF_FILE=<絶対パス>` で指定します。

```ini
CONFIG_ADAPTER_DHCP=n
CONFIG_ADAPTER_ADDRESS="192.168.250.100"
CONFIG_ADAPTER_MASK="255.255.255.0"
CONFIG_ADAPTER_GATEWAY="192.168.250.1"
```

### 通信タイマ

タイマは PLC と通信できる最短の周期 (RPI) を決めます。既定は 10 ms です。1 ms 構成は実機で未確認です。1 ms にした場合は、ビルドフォルダに生成される EDS (`build-quad-1ms/W6300-Virtual-IO.eds`) を PLC に登録してください。

### SPI の方式

W6300 とマイコンの間の通信方式です。クロックは [config/pio.overlay](../config/pio.overlay) の `spi-max-frequency` で変えられます。実機で確認したのは Single だけです。

PIO 構成では、[ボード用モジュール](../zephyr/CMakeLists.txt) が `w6300_pio.c` と `w6300_frame.c` を Zephyr の SPI ライブラリに登録します。`CONFIG_SPI=y` は W6300 の Ethernet ドライバーに必要です。`project,w6300-pio-spi` の接頭辞は[アプリ内の登録ファイル](../dts/bindings/vendor-prefixes.txt)で定義します。Zephyr 本体への追加設定は不要です。

**GPIO SPI は使わないでください。** TCP 接続を繰り返すとボード全体が停止します。Zephyr v4.5.1 の `spi_bitbang` ドライバに排他制御がなく、送信と受信の転送が競合するためと見ています。比較用に `config/spi-250k.overlay` と `config/spi-1m.overlay` を残しています。`-DW6300_GPIO_SPI=ON` と `-DEXTRA_DTC_OVERLAY_FILE=config/spi-1m.overlay` を一緒に指定します。
