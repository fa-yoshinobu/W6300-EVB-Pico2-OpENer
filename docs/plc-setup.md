# PLC の設定

## 設定値

EDS ファイルは [eds/W6300-Virtual-IO.eds](../eds/W6300-Virtual-IO.eds) です。EDS を使わずに手入力する場合は、次の値を設定します。

| 項目 | 値 |
|---|---|
| Vendor ID / Device Type / Product Code | 65535 / 12 / 2 |
| Revision | 1.0 |
| 入力 (T→O、ボード → PLC) | Assembly 100、16 バイト |
| 出力 (O→T、PLC → ボード) | Assembly 150、8 バイト、32 bit Run/Idle ヘッダ付き |
| Config | Assembly 151、0 バイト |
| 周期 (RPI) | 10 ms の倍数。最初は 20 ms を推奨 |
| 接続 | Class 1、固定長、周期トリガ |

バイト数に、ヘッダとシーケンス番号は含みません。

## 接続の種類

| 種類 | できること | O→T Assembly | 同時接続数の設定 |
|---|---|---|---|
| Exclusive Owner | 入力を読み、出力を書く | 150 (8 バイト) | 1 |
| Input Only | 入力を読む | 152 (0 バイト) | 3 |
| Listen Only | ほかの接続に相乗りして入力を読む | 153 (0 バイト) | 3 |

通常は Exclusive Owner を使います。Listen Only には、同じ入力をマルチキャストで受けている Exclusive Owner か Input Only が先に必要です。

必要なときだけ読み書きする Explicit メッセージも使えます。

## 入力データの並び

複数バイトの値は下位バイトが先です。

| バイト | 内容 |
|---|---|
| 0〜7 | PLC が最後に書いた出力値の折り返し |
| 8〜11 | 更新カウンタ (UDINT)。入力を作るたびに 1 増える |
| 12〜13 | チップ温度の 10 倍 (INT)。386 なら 38.6 ℃。取得できないときは −32768 |
| 14〜15 | 起動後の秒数 (UINT)。65536 秒で 0 に戻る |

出力の先頭バイトのビット 0 は、基板の LED に反映します。

> [!NOTE]
> 接続が切れても、折り返し値と LED は最後の値を保ちます。IDLE でも出力を止めません。

## EDS の登録

このリポジトリの EDS は、PLC の設定ツールに登録できることを確認していません。書式は、KV STUDIO と EtherNet/IP 構成ツール (三菱電機) に付属する EDS と比べて確認しました。

メニュー名はツールの版によって違うことがあります。

| ツール | 登録する場所 |
|---|---|
| KV STUDIO (キーエンス) | ユニットエディタ → EtherNet/IP 設定 → EDS ファイルの登録 |
| Sysmac Studio (オムロン) | ツール → EtherNet/IP コネクション設定 → 機器一覧の右クリック → EDS ライブラリの表示 |
| EtherNet/IP 構成ツール (三菱電機) | EDS の登録。使うユニットによってツールが異なることがあります |

Vendor ID 65535 を受け付けないツールもあります。

## 機器情報を変えるとき

[src/devicedata.h](../src/devicedata.h) と EDS を同時に変更し、`python tests/check_eds.py` で一致を確認します。製品には ODVA から取得した Vendor ID が必要です。
