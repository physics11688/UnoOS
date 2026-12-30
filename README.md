# UnoOS v0.1.6 — FlashFS

Arduino UNO R4 WiFi の RA4M1 で動く Unix 風 OS 試作。Arduino Core のスケッチとして動作し、内蔵 ESP32-S3 の純正ファームウェアやブートローダーを変更しません。

## 重要：ストレージと更新

**内蔵 8 KiB データFlash全体を UnoOS 専用とします。既存データを必ずバックアップしてください。** EEPROM ライブラリを使う他の処理と併用しないでください。スケッチ書き込み時のデータ保持も実機で未確認です。

- ファイルの内容はFlashに保存し、RAMにはノード情報と編集中のバッファだけを持ちます。
- 4 KiB × 2 バンク、各バンクは 1 KiB の消去ブロック4個。ヘッダー16 Bと24ノードのメタデータ696 Bを除いたファイル内容の合計上限は3,384 B（初期ファイル21 Bを含む）。1ファイル最大1,023 B、24ノード（ルートと初期ノードも含む）。
- `mkdir`, `touch`, `rm`, `echo >`, `echo >>` とエディタ保存は即時永続化。`save` は通常何も書きません。`load` は最新の有効バンクを読み直します。`/tmp` も永続化されます。
- 更新時は現用バンクを変更せず、別バンクのヘッダーブロックを先に消去し、残りを更新してからヘッダーブロックを最後に書きます。世代番号、長さ、データのCRC32を検証し、起動時に最新の有効なバンクを選びます。暗号学的な改ざん保護ではありません。
- 旧v1/v2スナップショットは読めます。旧データが先頭4 KiBに収まり新容量に収まる場合、最初の変更時に別バンクへ移行します。4 KiBをまたぐ旧データは読み取り専用。`cat` 等で退避してから初期化してください。新形式から旧版へのダウングレードは非対応です。
- 全バイトが0xFFの未使用ストレージなら初回変更で保存します。未知の形式・破損・消去値が異なる場合は初期ファイルを表示する読み取り専用モードになります。勝手に初期化しません。バックアップのうえ、明示的に初期化する場合のみ `format YES` を実行してください（**全データ消去**）。
- Flashは書き換え寿命があり、更新時にバンク内の使用ページを再書き込みします。高頻度ログや周期タスクからの連続保存には向きません。未変更のエディタ保存は書き込みを省略します。フラッシュ処理中は協調型タスクの実行が遅れる可能性があります。
- 電源断耐性はホスト上の模擬テストのみ。実機での停電、消去状態、ドライバや寿命の検証は未実施です。

## 書き込みと使用方法

Arduino IDE 2 のボードマネージャーで Arduino UNO R4 Boards をインストールし、`UnoOS/UnoOS.ino` を開き、Arduino UNO R4 WiFi を選択して通常の書き込みを行います。Core内蔵の DataFlashBlockDevice API を使用（追加ライブラリ不要を想定）。本環境には Arduino CLI/ARM ツールチェーンと実機がなく、ボード向けビルド・動作は未確認です。

```sh
arduino-cli core update-index
arduino-cli core install arduino:renesas_uno
arduino-cli compile --fqbn arduino:renesas_uno:unor4wifi UnoOS
arduino-cli board list
arduino-cli upload -p COM3 --fqbn arduino:renesas_uno:unor4wifi UnoOS
```

COM3 は実際のポートに変更。ターミナルは115200 baud、8N1、UTF-8、ソフトウェアフロー制御なし。ANSI対応の端末（80×24以上推奨）を使用し、Ctrl+S/Q、Ctrl+C/Vなどを端末が横取りしないようにしてください。WindowsはPuTTYのSerial接続、macOS/Linuxはpyserial等。Arduino IDEのシリアルモニタはシェルには使えますが、全画面エディタには不向きです。

```sh
python -m pip install pyserial
python -m serial.tools.miniterm --raw --eol LF COM3 115200
```

macOSは `python3`、`/dev/cu.usbmodem...` など。minitermの終了はCtrl+]。

```sh
free
df
mkdir /home/実験
micro /home/実験/メモ.txt
# 日本語を入力して Ctrl+S、Ctrl+Q
cat /home/実験/メモ.txt
reboot
cat /home/実験/メモ.txt
```

`help` でコマンド一覧。`echo 1 > /dev/gpio13` で基板LED、`cat /dev/adc0` で A0 のADC、`spawn blink 13 500` で点滅タスク、`ps` と `kill PID` で管理。外部回路の電圧・電流、ピン競合に注意してください。

## micro / nano

独自の軽量C++エディタ（本家microの移植ではありません）。日本語IMEはPC側を利用。UTF-8の日本語入力・ファイル名、全角幅、文字境界、検索、Undo/Redo、自動インデント、C/C++/Arduino/Python/Shell/JSON/INIの簡易ハイライトに対応。複雑な絵文字・結合文字は一部未対応。端末表示幅は固定です。

| micro キー | 機能 |
|---|---|
| Ctrl+S / Ctrl+Q | 保存 / 終了 |
| Ctrl+A / Shift+矢印 | 全選択 / 範囲選択 |
| Ctrl+C / Ctrl+X / Ctrl+V | エディタ内コピー / 切り取り / 貼り付け |
| Ctrl+Z / Ctrl+Y | Undo / Redo（5操作、合計512 Bまで） |
| Ctrl+F / Ctrl+N | 検索 / 次の一致 |
| Ctrl+D | 行複製 |
| Ctrl+E | コマンド（save, quit, help） |
| Ctrl+L | 再描画 |

nano は Ctrl+O 保存、Ctrl+X 終了、Ctrl+K 切り取り、Ctrl+U 貼り付け。どちらも最大1,023 B。`kernel.h` の UNOOS_ROOMY=1 はUndo履歴のみ2,048 Bに拡大し、Flash容量は変わりません。Wi-Fi・802.1X・遠隔シェル・スクリプト実行は未実装です。

## RAMとテスト

ホスト x86-64 GCC: sizeof(Kernel)=4,008 B（v0.1.5: 6,048 B）。ファイルデータ常駐プールなし。Arduino側HALには64 Bの読み出しキャッシュ、保存処理には1,024 Bのページバッファ（スタック）が別途必要。ホスト -Os の関数単体スタック見積りは commit 1,232 B、mount 912 B（呼び出しチェーン全体ではない）。Core、HAL、スタックを含む実機総RAM使用量は未計測。

```sh
g++ -std=c++17 -O2 -Wall -Wextra -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp tests/test.cpp -o test_uno
./test_uno
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp tests/test.cpp -o test_san
./test_san
g++ -std=c++17 -O2 -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp tests/simulator.cpp -pthread -o uno_sim
./uno_sim
```

シミュレータのストレージはプロセス内メモリで、`reboot` では保持されますがプロセス終了で消えます。Unix端末ではCtrl+]で終了。Windowsでのホストテストは未実施。

参照：Arduino Core DataFlashBlockDevice の公式ソース https://github.com/arduino/ArduinoCore-renesas/tree/main/libraries/BlockDevices 、ボード定義 https://github.com/arduino/ArduinoCore-renesas/blob/main/variants/UNOWIFIR4/pins_arduino.h 。
