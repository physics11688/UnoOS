# UnoPythonとの統合版（くわしい説明）

[トップへ戻る](../README.md)

UnoOSとUnoPythonを1つのファームウェアにしたものです。ボード上のエディタで `.py` を書いて保存し、`python /home/hello.py` で実行、`python` で対話モード（`exit()` で終了）に入れます。メニューにも「9 Pythonを使う」が出ます。UnoPythonなしの独立版（`UnoOS/UnoOS.ino`）もこれまでどおり使えます。

## ビルドと書き込み

[Python 3](https://www.python.org/downloads/)、Git、Arduino IDE 2（またはArduino CLI）が必要です。最初にUnoPythonを隣のフォルダに取得します（3つのOS共通）。

```sh
git clone https://github.com/physics11688/UnoPython.git ../UnoPython
git -C ../UnoPython checkout 7649809d9ce23b5b580b4a4b3b670a977d8de39b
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

- PCからは、[KakisuteApp](https://github.com/physics11688/KakisuteApp)のArduinoタブで書いて「実行」「ボードに保存」もできます。
- 対話モードの `:wifi` で、Wi-Fiの名前（1行目）とパスワード（2行目）を登録できます。`:end` の代わりに `:wifi` を閉じる命令として使い、`/home/wifi.txt` に暗号化せず保存します。登録後は `wlan.connect()` を引数なしで呼べます。
- エラーは、行番号と理由に続けてその行の内容も表示します。
- `/home/main.py` があると、起動の2秒後に自動実行します。その間に何かキーを押すと中止します。
- 実行中のCtrl+Cはそのプログラムだけを止めます。次の実行や対話モードには影響しません。
- PythonモードにはGPIO点滅タスクが動いていない時だけ入れます。その他のOSタスクは一時停止し、終了時に再スケジュールします。終了時にサーボとBLEは停止しますが、GPIOの出力とWi-Fi接続は残ります。
- ADCは14 bitで測り、`adc` コマンドでは従来どおり0〜1023、Pythonの `read_u16()` では0〜65535で表示します。
- 関数・ブロック・かっこの入れ子でメモリが足りなくなると、`not enough memory for this nesting` で停止しシェルに戻ります。

## 構成

```text
UnoOS                (メニュー、シェル、micro、FlashFS、入力の排他管理)
  BoardHAL           (独立版と統合版で共用)
  LanguageRuntime    (begin / input / tick / end)
    UnoPythonRuntime (integration/ のアダプター)
      UnoVM          (UnoPythonリポジトリ)
      BoardIO        (UnoPythonリポジトリの UnoBoardIO.h)
```

- `tools/build_integrated.py` が両方のソースを `build/UnoOSPython` に集め、UnoPythonの `tools/build.py` でビルドします。UnoPythonのコードはこのリポジトリに複製しません。
- `UnoOS/runtime.h`: 実行環境の小さな契約。Pythonのソースとエディタは2 KiBの作業領域を共用し、実行中だけ借ります。
- `RuntimeHost::readText / writeText`: 長さ付きUTF-8テキストの読み書き。データFlashの生アクセスは提供しません。Pythonの `open()` は未対応です。

## サイズ（Wi-Fi＋BLE版）

| | プログラムFlash | 静的RAM |
|---|---:|---:|
| 標準 | 175,796 B | 16,796 B |
| 公式無線ライブラリ版（`--official-radio`） | 203,812 B | 19,276 B |

GCC 13.2.1とRenesas Core 1.6.0のソースを使った手元のリンク結果です。公式ツールチェーンでは静的RAMが約2 KB大きくなります。残りをスタックとヒープで共有します。

**実機では未確認です。** Ctrl+C、保存、無線、長時間動作はPC上の模擬ボードでのテストだけです。

## ホスト統合試験

```sh
make test-unopython UNOPYTHON_DIR=../UnoPython/UnoPython      # カーネル＋実VM
make test-integrated UNOPYTHON_DIR=../UnoPython/UnoPython     # 統合スケッチ全体＋模擬ボード
make sanitize-unopython sanitize-integrated UNOPYTHON_DIR=../UnoPython/UnoPython
```

`test-integrated` は実際のスケッチの `setup()` / `loop()` を模擬のArduinoヘッダーで動かし、ファイル実行、対話モードの表示、Ctrl+C後の再実行、ADC、自動実行と中止、メモリ不足からの復帰を確認します。

参照：Arduino Core DataFlashBlockDevice の公式ソース https://github.com/arduino/ArduinoCore-renesas/tree/main/libraries/BlockDevices 、ボード定義 https://github.com/arduino/ArduinoCore-renesas/blob/main/variants/UNOWIFIR4/pins_arduino.h 。
