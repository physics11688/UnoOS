<p align="center"><img src="docs/images/hero.svg" alt="UnoOS：パソコンでPythonを書くと、USBでつないだボードが動く" width="960"></p>

**UnoOSは、マイコンボードを Python で動かすためのセットです。** エディタ、Python、ボード用のOSがひとつにまとまっています。

| 使えるボード | 無線 | 同時に動かす | 保存できる量 |
|---|:-:|:-:|---|
| Arduino UNO R4 WiFi | ○ | − | 約3.3 KB |
| Raspberry Pi Pico | − | ○ | 約1.4 MB |
| Raspberry Pi Pico W | ○ | ○ | 約0.8 MB |
| ESP32 Dev Module | ○ | ○ | 約2 MB |
| ESP32-S3 | ○ | ○ | 約2 MB以上 |

PicoとESP32でできることと配線の番号は、[PicoとESP32で使う](docs/boards.md)にまとめています。

> 🧪 **開発中です。** 動作はパソコン上の試験で確かめていますが、実際のボードではまだ確認していません。

## 🚀 はじめかた

<p align="center"><img src="docs/images/steps.svg" alt="1 USBでつなぐ、2 書き込む、3 実行を押す" width="960"></p>

1. [Releases](https://github.com/physics11688/UnoOS/releases) から、自分のパソコン用のファイルをダウンロードして展開します。
2. **UnoOS** を開き、ボードをUSBでつなぎます。画面の上の **ボード** で、つないだボードの名前を選びます。初めて使うPicoは、**BOOTSEL** ボタンを押したままつなぎます。
3. **⚡ 書き込み・Wi-Fi** → **書き込む** を押します。最初の1回だけです。
4. **▶ 実行** を押すと、プログラムが動きます。

| パソコン | ファイル |
|---|---|
| 🪟 Windows 10 / 11 | `UnoOS-windows.zip` |
| 🍎 macOS 11以降 | `UnoOS-macos.zip` |
| 🐧 Linux | `UnoOS-linux-x64.zip` / `UnoOS-linux-arm64.zip` |

Arduino IDEやPythonのインストールは要りません。

> [!WARNING]
> 書き込むと、今ボードに入っているプログラムは置き換わります。

## ✨ できること

<p align="center"><img src="docs/images/screen.png" alt="エラーの行、原因、直し方と修正ボタンが出ているUnoOSの画面" width="900"></p>

| | |
|---|---|
| 💡 **まちがいを直せる** | エラーの行、原因、直し方、正しい例を日本語で表示。押すだけで直せるボタンも出ます |
| ⌨️ **候補から選べる** | `Pin(` と打つと、使えるピン番号が説明つきで出ます。`import` は自動で入ります |
| 🔀 **同時に動かせる** | PicoとESP32では、LEDを点滅させながらボタンを見る、といった並行プログラミングができます |
| 📖 **サンプルつき** | LED、ボタン、サーボ、センサー、Wi-Fi。選んで実行するだけ |
| 🎨 **LEDに絵と文字** | （UNO）基板のLEDに出す絵を、画面でクリックして描けます。文字も流せます |
| 🎵 **部品をすぐ使える** | メロディー、カラーLEDテープ、温度・湿度、距離、Wi-Fiで合う時計 |
| ⬆️ **ひとりで動く** | 「ボードに保存」すると、次から電源を入れるだけで動きます |
| 📶 **Wi-Fiを登録** | 一度登録すれば `wifi.connect()` だけ。プログラムにパスワードを書きません |
| 🔑 **無線でも使える** | 合言葉を登録すると、USBなしで「実行」「停止」「ボードに保存」。ターミナルからは `unossh` |
| 🖥️ **ボードだけでも使える** | シリアル画面から、メニュー、エディタ、ファイル、Pythonが使えます |

## 🐍 最初のプログラム

基板のLEDが点滅します。配線は要りません。UNO以外のボードでは、選んだボードに合ったプログラムが最初から入っています。

```python
from machine import Pin
from time import sleep_ms

led = Pin(13, Pin.OUT)
while True:
    led.toggle()
    sleep_ms(500)
```

UNOなら、基板のLEDに文字も出せます。

```python
import matrix
matrix.show("HELLO")
```

<p align="center"><img src="docs/images/draw.png" alt="12×8個のLEDをクリックしてハートの絵を描く画面" width="420"></p>

## 🔑 USBなしで使う

1. ボードをUSBでつなぎ、**⚡ 書き込み・Wi-Fi** でWi-Fiと合言葉（8文字以上）を登録します。
2. ボードをUSBの充電器などにつなぎます。10〜20秒ほどでWi-Fiにつながります。
3. 同じWi-Fiのパソコンで、いつもどおり **実行** を押します。

ターミナルからは `unossh` でボードの画面を開けます。UnoOSと同じフォルダに入っています。

| | コマンド |
|---|---|
| Windows | `.\unossh.exe 192.168.1.50` |
| macOS / Linux | `./unossh 192.168.1.50` |

数字はボードのアドレスで、登録したときに表示されます。一度つないだら省略できます。終わるときは `Ctrl+]` を押します。名前は似ていますが、ふつうの `ssh` コマンドではつながりません。

## 🧩 しくみ

<p align="center"><img src="docs/images/inside.svg" alt="エディタがプログラムをUSBで送り、ボードの中のUnoPythonとUnoOSが動かす" width="960"></p>

UNOは小さなボードなので、大きさに限りがあります。PicoとESP32では、使えるメモリーがずっと多く、たくさんのデータを扱えます。

| | 上限 |
|---|---|
| 1つのプログラム | 中身のある行が500行、全体で16,383バイト（日本語は1文字3バイト） |
| 関数／全体で使える変数 | 16個／40個 |
| ボードに保存できるファイル | 短いファイルは合計で約3.3 KB。長いプログラムは別に32 KB |

- `input()` や f文字列（`f"..."`）など、使えない書き方もあります。使える命令は[UnoPythonのAPI](https://github.com/physics11688/UnoPython/blob/main/docs/api.md)にあります。
- 登録したWi-Fiのパスワードは、ボードの中に暗号化せずに保存されます。無線の鍵も同じです。ボードを人に渡す前に、シリアル画面で `rm /home/wifi.txt` と `rm /home/remote.txt` を実行して消してください。

## 🆘 こまったとき

| こんなとき | ためすこと |
|---|---|
| ボードが見つからない | データ通信ができるUSBケーブルに替える。別のUSB端子に挿す |
| 使用中と出る | Arduino IDEのシリアルモニタを閉じる |
| ESP32が見つからない | 基板のUSBチップ（CP2102やCH340）のドライバーをパソコンに入れる |
| 書き込みが始まらない（UNO） | 基板のリセットボタンを素早く2回押して、もう一度 |
| 書き込みが始まらない（Pico） | USBを抜き、BOOTSELボタンを押したままつなぐ |
| 書き込みが始まらない（ESP32） | BOOTボタンを押したままRST（EN）ボタンを1回押し、BOOTを離す |
| 保存できないと出る | 「書き込み・Wi-Fi」→「うまく保存できないとき」で初期化する（保存したファイルは消えます） |
| 無線でつながらない | ボードと同じWi-Fiか確かめる。Wi-Fiの設定によっては、機器どうしの通信が止められています（学校などに多い）。ボードのアドレスが変わったときは、USBでつないで登録し直す |
| Wi-Fiにつながらない | 2.4GHzのWi-Fiか、名前とパスワードが正しいか確かめる |

## 📚 もっと知る

- [PicoとESP32で使う](docs/boards.md)
- [ボードの中の使い方と保存のしくみ](docs/reference.md)
- [統合版のビルドと使い方の違い](docs/integrated.md)
- [UnoPython](https://github.com/physics11688/UnoPython)（ボードの上のPython）
- [KakisuteApp](https://github.com/physics11688/KakisuteApp)（エディタの元になったアプリ）

<details>
<summary>🛠️ 自分で配布ファイルを作る</summary>

[Python 3](https://www.python.org/downloads/)、[Go](https://go.dev/dl/)、Git、Arduino IDE 2（またはArduino CLI）が必要です。

```sh
git clone https://github.com/physics11688/UnoPython.git ../UnoPython
git -C ../UnoPython checkout 9afa004d886b6393aac45d0bcd000863c60aae27
git clone https://github.com/physics11688/KakisuteApp.git ../KakisuteApp
git -C ../KakisuteApp checkout db06416f3c26d83b6a05d9f3714af7638c49e72e
python3 tools/build_app.py
```

UNO R4 WiFi の統合版は専用の Arduino Core 1.6.0 を使います。標準の USB 接続は ESP32-S3 経由です。3 本の UART と A4・A5 の I²C コントローラを残し、UnoPython が使わないネイティブ USB、Wire1、I²C のターゲット動作を省きます。UnoOS のファイル操作には Flash を直接使い、Core 側の Storage 診断出力と POSIX ファイル用の管理領域を省きます。SPI は標準端子 D11・D12・D13 の専用 SPI0 を使い、SCI による代替動作は組み込みません。専用ツールチェーンだけが変更対象です。比較用に従来構成を作る場合は `python3 tools/build_integrated.py --standard-core` を実行します。`--official-radio` も従来構成です。

統合版では、Python が停止している間だけ VM のバイト配列領域をシェル入力、出力先パス、エディタの取り消し履歴に使います。内訳は順に192、96、864バイトです。日本語の案内はビルド時に辞書圧縮し、表示時にスタック上の 64 バイトのバッファで復元します。エディタの状態表示は従来の書式出力と同じ 256 バイトの領域で復元し、画面幅に合わせます。UnoPython の固定エラー文もビルド時に圧縮します。例外の分類、変数への代入、表示の際にスタック上の 80 バイトで復元します。ユーザーが raise で渡す文字列と KeyboardInterrupt はそのまま扱います。

UNO のファイル名は保存済みの Flash から必要なときに読みます。24 件の管理表は 1 件 8 バイトで、新規作成・改名時に 24 バイトを共有します。読み出しキャッシュは 32 バイトです。保存形式やファイル名の長さは変わりません。

これで作ると、書き込めるのはArduinoだけです。PicoとESP32のファームウェアは `tools/build_micropython.py` で作り、`--boards build/boards` を付けて入れます（[くわしく](docs/boards.md#自分でビルドする)）。

Windowsでは最後の行を `py tools/build_app.py` にします。結果は `build/app` に入ります。`v` で始まるタグをpushすると、GitHub Actionsが配布ファイルを作り、下書きのリリースに入れます。

</details>
