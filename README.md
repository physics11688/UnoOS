# UnoOS v0.1.8 — はじめてのArduino OS

Arduino UNO R4 WiFi の RA4M1 で動く Unix 風 OS 試作。Arduino Core のスケッチとして動作し、内蔵 ESP32-S3 の純正ファームウェアやブートローダーを変更しません。

## はじめて使う人へ

10代の初学者が、コマンドを知らなくてもArduinoで文章作成・ファイル保存・LED実験・プログラミングを体験できるよう、起動時は日本語の番号メニューを表示します。外付けディスプレイや特殊なネットワーク設定は不要です。先生がスケッチを書き込んだ後、PCとボードをUSBで接続して使います。

```text
===== UnoOS | はじめよう =====
 1  メモを書く
 2  ファイルを開く・作る
 3  Arduino LED・センサー実験
 4  LEDプログラムを作る
 5  LEDプログラムを実行する
 6  はじめてガイド
 7  編集モードを切り替える
 0  コマンド入力に切り替える
```

### 授業の準備

1. 下記の書き込み手順は先生が行い、生徒はUSBケーブルで接続します。
2. Arduino IDEのシリアルモニタで **115200 baud、改行あり（LFまたはCRLF）** に設定します。日本語表示にはUTF-8が必要です。
3. 画面が空の場合はEnterを送信するか、`menu` と入力します。番号を送信するだけで操作できます。

既定は **かんたんモード**。ファイルを開くと内容を行番号付きで表示し、次の操作を選べます。ANSI画面制御や制御キーを必要としません（入出力はホストで試験済み、Arduino IDEと実機の組み合わせは未確認）。

| 番号 | 操作 |
|---|---|
| 1 | 行を追加（次に本文を送信） |
| 2 | 行を変更（行番号を送信し、続けて新しい内容を送信） |
| 3 | 行を削除（行番号を送信） |
| 4 | 一覧の次の8行 |
| 5 | 保存してメニューに戻る |
| 6 | 元に戻す |
| 0 | 戻る（未保存なら確認） |

新しいファイルを作るにはメインメニューの2、N、ファイル名の順です。ファイル名に日本語・空白を使用できます（最大23バイト、`/`は不可）。1行の入力は191バイトまで、1ファイルは1,023バイトまで。複数行をまとめて貼る場合はmicroを使用してください。

**通常のmicroエディタ**を使いたい場合はANSI対応端末でメインメニューの7を選びます。日本語の保存・終了案内が付いた全画面エディタに切り替わります（Ctrl+S / F2 保存、Ctrl+Q / F10 終了）。メニューの7をもう一度選ぶか再起動すると簡単モードに戻ります。シェルからの `micro FILE` は常に従来の全画面版です。

### 3つの練習

- メモを書く：メニュー1 → 行を追加 → 保存して戻る → メニュー2で開き直す。
- LED実験：メニュー3 → 点灯、消灯、点滅の番号を選び、D13の基板LEDを観察する。A0の読み出しもできます。外部回路の接続は先生がボードの仕様に従って確認してください。
- プログラムを作る：メニュー4 → サンプルの `repeat 3` や `sleep 300` の行を変更 → 保存 → メニュー5で実行。実行中は **0 + Enter** かCtrl+Cで停止できます。

案内メニューから消去・フォーマット操作は提供しません（誤操作を避けるためのUIで、権限管理ではありません）。既存データが保護された読み取り専用状態では保存できません。先生に相談してください。通常のコマンドは引き続き使用可能で、メニュー0でLinux風のシェル、`menu` で初心者メニューに戻れます。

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

COM3 は実際のポートに変更。通信は115200 baud、8N1、UTF-8、ソフトウェアフロー制御なし。全画面micro/nanoを使う場合はANSI対応の端末（80×24以上推奨）を使用し、Ctrl+S/Q、Ctrl+C/Vなどを端末が横取りしないようにしてください。WindowsはPuTTYのSerial接続、macOS/Linuxはpyserial等。Arduino IDEのシリアルモニタは既定のかんたんメニュー・行編集・実験に使用できる設計です。全画面micro/nanoにはANSI対応端末を使ってください。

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

## シェル操作

v0.1.7でシリアル端末での対話操作を改善しました。UTF-8の文字境界を保ち、80桁端末で長いコマンドは左右にスクロールします（より狭い端末・複雑な絵文字の表示は保証しません）。

| キー | 機能 |
|---|---|
| ← / →、Home / End | カーソル移動 |
| ↑ / ↓、Ctrl+P / Ctrl+N | コマンド履歴（新しい順、RAM合計256 B） |
| Tab | コマンド名・単純なパスの補完、候補一覧（日本語対応） |
| Backspace / Delete、Ctrl+D | 前 / 次の文字を削除 |
| Ctrl+A / Ctrl+E | 行頭 / 行末 |
| Ctrl+B / Ctrl+F | 左 / 右 |
| Ctrl+K / Ctrl+U / Ctrl+C | 行末まで削除 / 行全体を消去 / 入力を中止 |

パス補完は引用符・エスケープを含まない入力、空白やシェル特殊文字のない通常ファイル・ディレクトリが対象です（仮想デバイス名は対象外）。履歴は再起動で消えます。履歴の参照中は未実行の入力を保持せず、最新の履歴から↓を押すと空行になります。入力が容量を超えた場合は切り詰めて実行せず、Ctrl+UまたはCtrl+Cでやり直せます。

```sh
cp /home/実験/メモ.txt /tmp
mv /tmp/メモ.txt /tmp/控え.txt
grep -n "日本語" /tmp/控え.txt
wc /tmp/控え.txt
head -n 3 /tmp/控え.txt
tail -n 3 /tmp/控え.txt
history
```

- `cp` は通常ファイルのみ、`mv` はファイルとディレクトリに対応。既存の宛先は上書きせず、移動先に親自身を含む循環や仮想ファイルへの操作を拒否します。コピー・移動は1回のFlashトランザクションで永続化します。
- `grep` は正規表現ではなくUTF-8の固定文字列検索です。`wc` はLF数、ASCII空白区切りの単語数、バイト数を表示します（日本語の形態素解析はしません）。`head` と `tail` は既定10行、`-n N` で行数指定。検索や表示コマンドは出力リダイレクトに対応しますが、パイプ・終了ステータスは未対応です。

## 小さなプログラム（`sh`）

v0.1.8では、保存したテキストファイルを1行ずつ実行する独自の小さなスクリプト機能を追加しました。POSIXのshではありません。メニュー4は初回のみ以下のサンプルを編集バッファに読み込み、明示的に保存したときにだけ `/home/led.sh` を作成します。既存のファイルを勝手に上書きしません。

```sh
# LEDを3回点滅させよう
repeat 3
  gpio 13 1
  sleep 300
  gpio 13 0
  sleep 300
end
echo "できた！"
```

実行：メニュー5、またはシェルで `sh /home/led.sh`。停止：`0` とEnter、またはCtrl+C。

| 命令 | 意味 |
|---|---|
| `echo TEXT` | 文章を表示 |
| `gpio 13 1` / `gpio 13 0` | D13を点灯 / 消灯 |
| `adc 0` | A0の読み出し |
| `sleep MS` | 0〜60,000ミリ秒待つ |
| `repeat N` ... `end` | 1〜100回繰り返す（入れ子不可） |
| `# コメント` | 行頭コメント（先頭の空白可） |

1回のtickで最大1行を処理し、sleep中も既存の点滅・カウンタタスクは動作します。シェルの引用符・エスケープを使えます。読み取り系の `cat`, `ls`, `pwd`, `uptime`, `wc`, `grep`, `head`, `tail`, `ps`, `df`, `free` と `pwm` も利用可能です。スクリプト内からファイルを書き換える操作、リダイレクト、再帰実行、変数、条件分岐、パイプは未対応。エラーの行番号を表示して停止します。実行済みのGPIO操作を巻き戻す機能はありません。メニュー5から実行したLED練習は終了・中断時にD13を消灯します。シェルの `sh` では出力状態を維持します。

## micro / nano

独自の軽量C++エディタ（本家microの移植ではありません）。日本語IMEはPC側を利用。UTF-8の日本語入力・ファイル名、全角幅、文字境界、検索、Undo/Redo、自動インデント、C/C++/Arduino/Python/Shell/JSON/INIの簡易ハイライトに対応。複雑な絵文字・結合文字は一部未対応。端末表示幅は固定です。

| micro キー | 機能 |
|---|---|
| Ctrl+S / Ctrl+Q | 保存 / 終了 |\n| F2 / F10 | 保存 / 終了（対応する端末で） |
| Ctrl+A / Shift+矢印 | 全選択 / 範囲選択 |
| Ctrl+C / Ctrl+X / Ctrl+V | エディタ内コピー / 切り取り / 貼り付け |
| Ctrl+Z / Ctrl+Y | Undo / Redo（5操作、合計512 Bまで） |
| Ctrl+F / Ctrl+N | 検索 / 次の一致 |
| Ctrl+G | 行番号を指定して移動 |
| Ctrl+Home / Ctrl+End | ファイルの先頭 / 末尾 |
| Ctrl+D | 行複製 |
| Ctrl+E | コマンド（save, quit, help） |
| Ctrl+L | 再描画 |

上下移動は短い行を挟んでも目標の表示列を維持します。行ジャンプやエディタコマンドを入力した後は検索語の再入力が必要です。

nano は Ctrl+O 保存、Ctrl+X 終了、Ctrl+K 切り取り、Ctrl+U 貼り付け。どちらも最大1,023 B。`kernel.h` の UNOOS_ROOMY=1 はUndo履歴のみ2,048 Bに拡大し、Flash容量は変わりません。Wi-Fi・802.1X・遠隔シェルは未実装です。

## RAMとテスト

ホスト x86-64 GCC: sizeof(Kernel)=4,312 B（v0.1.7: 4,288 B、v0.1.6: 4,008 B、v0.1.5: 6,048 B）。今回の増分は24 B。メニュー状態・スクリプト位置などの小さな管理情報のみで、既存の行・編集バッファを再利用。ファイルデータ常駐プールなし。Arduino側HALには64 Bの読み出しキャッシュ、保存処理には1,024 Bのページバッファ（スタック）が別途必要。ホスト -Os の関数単体スタック見積りは commit 1,232 B、mount 912 B（呼び出しチェーン全体ではない）。Core、HAL、スタックを含む実機総RAM使用量は未計測。

```sh
g++ -std=c++17 -O2 -Wall -Wextra -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp UnoOS/learning.cpp tests/test.cpp -o test_uno
./test_uno
g++ -std=c++17 -O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -no-pie -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp UnoOS/learning.cpp tests/test.cpp -o test_san
./test_san
g++ -std=c++17 -O2 -IUnoOS UnoOS/kernel.cpp UnoOS/editor.cpp UnoOS/learning.cpp tests/simulator.cpp -pthread -o uno_sim
./uno_sim
```

シミュレータでも起動時に日本語メニューが出ます。既定の簡単モードはEnterで操作します。シミュレータのストレージはプロセス内メモリで、`reboot` では保持されますがプロセス終了で消えます。Unix端末ではCtrl+]で終了。Windowsでのホストテストは未実施。

参照：Arduino Core DataFlashBlockDevice の公式ソース https://github.com/arduino/ArduinoCore-renesas/tree/main/libraries/BlockDevices 、ボード定義 https://github.com/arduino/ArduinoCore-renesas/blob/main/variants/UNOWIFIR4/pins_arduino.h 。
