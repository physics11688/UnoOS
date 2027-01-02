# UnoPythonとの統合版（くわしい説明）

[トップへ戻る](../README.md)

UnoOSとUnoPythonを1つのファームウェアにしたものです。ボード上のエディタで `.py` を書いて保存し、`python /home/hello.py` で実行、`python` で対話モード（`exit()` で終了）に入れます。メニューにも「9 Pythonを使う」が出ます。UnoPythonなしの独立版（`UnoOS/UnoOS.ino`）もこれまでどおり使えます。

## ビルドと書き込み

[Python 3](https://www.python.org/downloads/)、Git、Arduino IDE 2（またはArduino CLI）が必要です。最初にUnoPythonを隣のフォルダに取得します（3つのOS共通）。

```sh
git clone https://github.com/physics11688/UnoPython.git ../UnoPython
git -C ../UnoPython checkout 317947b31b4850ce7c50cbfd81bfbaff48a54bf6
```

ボードをUSBでつなぎ、UnoOSのフォルダで使っているOSの行を実行します。ボードを探し、ビルドして書き込みます。初回は固定版の開発ツールをUnoPythonの `build/` に取得するため時間がかかります。

| OS | 開くアプリ | コマンド |
|---|---|---|
| Windows | PowerShell | `py tools/build_integrated.py --port auto` |
| macOS / Linux | ターミナル | `python3 tools/build_integrated.py --port auto` |

- ボードが見つからない、または複数つないでいるときは、`auto` を `COM5`（Windows）や `/dev/cu.usbmodem...`（macOS）のようなポート名に変えます。
- **置き場所**: ホームディレクトリの下ならどこでも構いません（日本語のユーザー名や長いパスにも対応）。
- **macOS（M1以降）**: Rosettaが必要です。まだなければ `softwareupdate --install-rosetta` を実行します。

`--port auto` を外すとビルドだけ行います。`--profile wifi` / `--profile ble` で無線を片方に絞れます。`--official-radio` を付けると、Arduinoの公式無線ライブラリを使う大きい版になります。

**UnoPython単体版からの書き換え**：`:save` したプログラムは引き継がれません。同じデータFlashを使うため、UnoOSは中身を守って読み取り専用で起動します。元のコードがPCにあることを確かめてから `format YES` で初期化してください。

## 使い方の違い

| UnoPython単体版 | 統合版 |
|---|---|
| `:paste` で転送 | 同じ（`python` の対話モードで）。または `micro /home/hello.py` に貼り付けて Ctrl+S |
| `:run` | `python /home/hello.py` |
| `:save`（電源オンで自動実行） | `/home/main.py` という名前で保存 |
| `:erase` | `rm /home/main.py`（または `mv` で別名にする） |
| `tools/upload.py` | 同じ。`--save` で `/home/main.py` に保存（`--store` は `--save` と一緒に使う） |

- PCからは、[KakisuteApp](https://github.com/physics11688/KakisuteApp)のマイコンタブで書いて「実行」「ボードに保存」もできます。
- 対話モードの `:wifi` で、Wi-Fiの名前（1行目）とパスワード（2行目）を登録できます。`:end` の代わりに `:wifi` を閉じる命令として使い、`/home/wifi.txt` に暗号化せず保存します。登録後は `wlan.connect()` を引数なしで呼べます。
- UNOで「Python 対話」を有効にし、実行後に「メモリを見る」を押すか、対話モードの `:mem` で文字列・bytes・コレクションの現在の使用量とピークを確認できます。スタックとヒープの間隔は取得できた時点の最小値で、正確な空きRAMではありません。
- エラーは、行番号と理由に続けてその行の内容も表示します。
- `/home/main.py` があると、起動の2秒後に自動実行します。その間に何かキーを押すと中止します。
- 実行中のCtrl+Cはそのプログラムだけを止めます。次の実行や対話モードには影響しません。
- PythonモードにはGPIO点滅タスクが動いていない時だけ入れます。その他のOSタスクは一時停止し、終了時に再スケジュールします。終了時にサーボとBLEは停止しますが、GPIOの出力とWi-Fi接続は残ります。
- ADCは14 bitで測り、`adc` コマンドでは従来どおり0〜1023、Pythonの `read_u16()` では0〜65535で表示します。
- 関数・ブロック・かっこの入れ子でメモリが足りなくなると、`not enough memory for this nesting` で停止しシェルに戻ります。

## 無線での操作（`unossh`）

`/home/remote.txt` に鍵があると、ボードは登録済みのWi-Fiに自分でつながり、TCPの2222番で待ちます。鍵がなければ無線には触りません。登録はアプリの「書き込み・Wi-Fi」で行います。対話モードの `:remote` で状態がわかります。

| `:remote` の表示 | 意味 |
|---|---|
| `[REMOTE 192.168.1.50]` | 待ち受け中。このアドレスにつなぐ |
| `[REMOTE WAIT]` | Wi-Fiにつながるのを待っている |
| `[REMOTE OFF]` | 鍵が登録されていない |
| `[REMOTE NONE]` | 無線に対応しない版（公式無線ライブラリ版、BLEだけの版） |

- **中身**: USBのシリアル画面と同じ文字のやりとりです。USBの画面にも同じものが出ます。つなげるのは同時に1台です。
- **暗号**: ChaCha20-Poly1305（RFC 8439）。鍵はパソコンが合言葉からPBKDF2-SHA256（60万回）で作り、USBで渡します。ボードもパソコンも合言葉は保存しません。接続ごとに両方が出す乱数で新しい鍵にするため、録音した通信を送り直しても使えません。
- **弱いところ**: 鍵の取り決めを省いて軽くしているので、あとで鍵が知られると、録音されていた過去の通信も読まれます。鍵はボードとパソコンに暗号化せずに保存します。インターネットには公開せず、家や教室のWi-Fiの中で使ってください。
- **プログラムとの関係**: 登録済みのWi-Fiを使うプログラムは、接続を共用します。アクセスポイント、Bluetooth、`disconnect()`、ほかのWi-Fiを使うプログラムでは、無線の操作が切れます。Pythonを終えると、自分でつなぎ直します。
- **速さ**: 実行中は、つないでいれば0.06秒ごと、待ち受けだけなら0.5秒ごとに無線を確認します。そのたびに数ミリ秒止まることがあります。止めたくないときは `rm /home/remote.txt` で無効にします。鍵を削除・変更すると、接続中の端末も切断されます。鍵を登録し直したときは、結果を返してから切断します。鍵の設定はファイルシステムの更新時だけ再確認します。

## 構成

```text
UnoOS                (メニュー、シェル、micro、FlashFS、入力の排他管理)
  BoardHAL           (独立版と統合版で共用)
  LanguageRuntime    (begin / input / tick / end)
    RemoteLink       (integration/ の無線の画面と暗号)
    UnoPythonRuntime (integration/ のアダプター)
      UnoVM          (UnoPythonリポジトリ)
      BoardIO        (UnoPythonリポジトリの UnoBoardIO.h)
```

- `tools/build_integrated.py` が両方のソースを `build/UnoOSPython` に集め、UnoPythonの `tools/build.py` でビルドします。UnoPythonのコードはこのリポジトリに複製しません。
- `UnoOS/runtime.h`: 実行環境の小さな契約。Pythonのソースとエディタは2 KiBの作業領域を共用し、実行中だけ借ります。
- `RuntimeHost::longBegin / longAdd / longEnd / longSave`: 作業領域に入らないプログラムを、ファームウェアの後ろの空きFlashへ順に書き、コピーせずに実行・保存します（下の「長いプログラム」）。
- `RuntimeHost::readText / writeText`: 長さ付きUTF-8テキストの読み書き。データFlashの生アクセスは提供しません。Pythonの `open()` は未対応です。

## 軽量化の実験版（research/r4-footprint）

UNO R4 WiFi の標準 USB ブリッジ構成（Renesas Core 1.6.0 の `NO_USB`）では、RA4M1 の未使用の `SerialUSB` インスタンスを省きます。PC 側の `Serial`、外部機器用の `Serial1`、無線モジュール用の `Serial2` は従来の UART を使います。ESP32 のファームウェアは変更しません。比較用に `--keep-native-usb` を付けると、元のインスタンスを残してビルドできます。このオプションは USB の接続先を切り替えません。

UnoPython の I²C は A4/A5 のコントローラー、SPI は D11〜D13 の専用回路を使います。専用ビルドでは、これらのピンで使わないドライバーの初期化と割り込み登録を省きます。この構成では使わない CAN と RTC の割り込み登録も省きます。別のバス構成、I²C ターゲット動作、CAN や RTC を追加する場合は `--keep-bus-drivers` で元のドライバーを残せます。どちらの経路も実機のセンサーでの確認はまだです。

整数の加減乗算を Cortex-M4 のインラインアセンブラで試すには、ビルド時に `--thumb-math` を追加します。標準設定では C++ のままです。速度は実機未測定です。

標準ビルドでは、UnoPython のサーボ上限に合わせて内部テーブルを4個分にします。Storage の標準ファイル記述子テーブルは入出力・エラー出力と予備の計4枠です。FlashFS と EEPROM はブロック単位で直接読み書きします。Storage の診断用バッファは診断時だけスタックを128バイト使います。低レベルの診断行は127バイトを超えると末尾が省略されます。保存ファイルや Python の出力の上限は変わりません。変更はビルド専用のツールチェーンに限ります。

シェルと Python の定型エラー文は、統合スケッチを組み立てるときに `tools/pack_errors.py` で圧縮します。エラー時には80バイトの出力バッファに展開し、例外の分類や表示に使います。自分で `raise` した日本語のメッセージはそのまま扱います。CI では C++ の展開結果を元の全文と照合します。

## RAMを節約するには

ビルド時に `--low-ram` または `--tiny-ram` を1つ選びます。次は静的RAMを最も節約する構成です。ボードへの書き込みは行いません。Windows では `python3` を `py` に置き換えてください。

```sh
python3 tools/build_integrated.py --tiny-ram
```

- 標準版は、文字列用の 2,048 B と `bytes` 用の 1,152 B を別々に確保します。
- 省RAM版（`--low-ram`）では、この2種類で合計 2,048 B を共有します。`bytes` を 1,152 B 使うと、文字列や変数名、終端文字などに使えるのは最大 896 B です。1回で扱うデータの上限は引き続き 512 B です。
- 最小RAM版（`--tiny-ram`）は、文字列と `bytes` を合わせて 1,344 B まで使えます。`bytes` が 1,152 B を占めると、変数名や文字列用の残りは最大 192 B です。日本語の多くはUTF-8で1文字3 Bを使います。LEDの点滅やセンサーの読み取りなど、小さなプログラムに向いています。
- 共有領域を使う版では、Python 対話で `:mem` と入力すると `Shared space left B` に残りバイト数が表示されます。容量不足が続くときは、共有領域の大きい省RAM版か、オプションを外した標準版に戻してください。

最小RAM版だけは、Python関数のローカル変数を呼び出し中にスタックに確保します。3段までの呼び出しと各段8変数の上限は同じです。深く呼び出すとスタック使用量が増えるため、静的RAMの削減量と実行時の空きRAMの増加量は一致しません。

## サイズ（Wi-Fi＋BLE版、500行対応、Linux CI）

| | プログラムFlash | 静的RAM |
|---|---:|---:|
| 標準 | 178,588 B | 15,256 B |
| 省RAM版（`--low-ram`） | 178,884 B | 14,104 B |
| 最小RAM版（`--tiny-ram`） | 178,212 B | 13,096 B |
| 公式無線ライブラリ版（`--official-radio`） | 196,380 B | 17,752 B |

公式ツールチェーン（Renesas Core 1.6.0）での自動ビルドの実測です。標準版の Linux CI では Flash 175 KiB、静的 RAM 15 KiB を上限として検査します。省RAM版の静的 RAM の上限は 14 KiB、最小RAM版は 13,107 B（32 KiB の40%未満）です。残り RAM は標準版で 17,512 B、省RAM版で 18,664 B、最小RAM版で 19,672 B です。この領域をスタックとヒープで共有するため、実行中の空き容量はプログラムによって変わります。

**実機では未確認です。** Ctrl+C、保存、無線、長時間動作はPC上の模擬ボードでのテストだけです。

## ホスト統合試験

```sh
make test-unopython UNOPYTHON_DIR=../UnoPython/UnoPython      # カーネル＋実VM
make test-integrated UNOPYTHON_DIR=../UnoPython/UnoPython     # 統合スケッチ全体＋模擬ボード
make test-remote UNOPYTHON_DIR=../UnoPython/UnoPython         # 無線の操作と暗号
make sanitize-unopython sanitize-integrated UNOPYTHON_DIR=../UnoPython/UnoPython
```

`test-integrated` は実際のスケッチの `setup()` / `loop()` を模擬のArduinoヘッダーで動かし、ファイル実行、対話モードの表示、Ctrl+C後の再実行、ADC、自動実行と中止、メモリ不足からの復帰を確認します。

参照：Arduino Core DataFlashBlockDevice の公式ソース https://github.com/arduino/ArduinoCore-renesas/tree/main/libraries/BlockDevices 、ボード定義 https://github.com/arduino/ArduinoCore-renesas/blob/main/variants/UNOWIFIR4/pins_arduino.h 。

## 長いプログラム

作業領域は2048バイトで、プログラムの本文と行の表（1有効行4バイト）がここに収まれば、RAMだけで動きます（本文が約1850バイトを超えると、送る途中でFlashに移ります）。収まらないプログラムは、コードFlashの最後の32 KiB（公式の無線ライブラリを使うビルドでは16 KiB）に置き、UnoPythonがそこから直接読んで実行します。

- **上限**: 1つ16,383バイト、500有効行。このとき作業領域には行の表だけを置きます。
- **送るとき**: 1行ごとに `... ` を待ってください。Flashを書く間（1回の消去は通常数ミリ秒〜十数ミリ秒）は割り込みを止めるため、待たずに送ると文字が抜けます。KakisuteAppは待ちます。
- **保存**: 名前・位置・長さ・CRC32だけをデータFlashの一覧に書きます。本文を書き終えてから一覧を切り替えるので、途中で電源が切れても前のプログラムが残ります。`cp` は本文を共有します。
- **直して実行するとき**: 前にFlashへ書いたプログラム（起動直後は保存済みのもの）と1行ずつ比べ、違う行だけをRAMに置きます。同じ行は、移動やコピーをしていてもFlashのものを使います。違う行・場所の一覧・行の表が2048バイトに入らなくなったとき、または保存するときだけ、全文を新しい場所に書きます。300行なら、変えた行が合計で約800バイトになるまで書きません。500行に近いと余りはほとんどありません。
- **寿命**: RA4M1のコードFlashの書き換えは、1ブロック（2 KiB）あたり最低1,000回です（データシートRev.1.10、表2.69）。書くたびに次の空きへ移ります。300行前後から始めて1,500回直しては実行する試験（ときどき保存）では、消去は全ブロック合計で115回でした。毎回まったく違う約6 KBのプログラムを120回送る試験では、1ブロックの消去は、保存済みの位置によって最大35〜60回でした。短いプログラムの実行ではFlashに書きません。
- **大きいプログラム**: 領域の3分の1を超えるものは端に寄せ、次の版を保存する空きを残します。それでも前回のものを消さないと入らないときは、結果を `AGAIN` と返します。もう一度同じものを送ってください（KakisuteAppは自動で送ります）。
- **ファームウェアの更新**: ブートローダーは書き込む範囲だけを消すので、長いプログラムは残ります。大きくなったファームウェアが重なったときは、CRCで見つけて一覧から外し、起動時に知らせます。
- **ボードのエディタ**: `nano` / `micro` で開けるのは2047バイトまでです。長いものはKakisuteAppで編集します。
- **古いUnoOSへ戻すとき**: 長いプログラムの入った一覧は読めません。
- **未確認**: Flashを書く手順はRenesasのドライバーと照らし合わせ、RAMに置かれることも機械語で確認しましたが、実機では動かしていません。

## 日本語メッセージの編集

メニュー、ガイド、ヘルプ、エディタの翻訳は `tools/ui_text.json` にあります。文面を変更したらリポジトリのルートで次を実行し、生成された `UnoOS/UiText.h` も一緒にコミットします。通常の Arduino ビルドでは生成作業は不要です。

```sh
python3 tools/pack_ui.py
python3 tools/pack_ui.py --check
python3 tests/check_ui.py
```

最後のテストは g++ を使い、4種類のバッファサイズで原文との一致と UTF-8 の文字境界を確認します。辞書を使うのは固定メッセージだけです。ユーザーが入力した文や保存ファイルは従来の形式のままです。
