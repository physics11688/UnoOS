# PicoとESP32で使う

UnoOSは、Arduino UNO R4 WiFi のほかに4種類のボードで動きます。UNOより大きなプログラムを書けて、いくつかの仕事を同時に進められます。

> 🧪 **実際のボードではまだ確認していません。** UnoOSとPythonの部分はパソコン上の試験で、ESP32のファームウェアはEspressifのエミュレーターでも動かしています。USB、無線、ピンの動作は、エミュレーターでは試せません。

## ボードと配線の番号

`Pin(番号)` の番号は、基板に書いてある GP や GPIO の番号と同じです。

| ボード | 基板のLED | アナログ入力 |
|---|---|---|
| Raspberry Pi Pico | `Pin(25)` | 26、27、28 |
| Raspberry Pi Pico W | `Pin("LED")` | 26、27、28 |
| ESP32 Dev Module | `Pin(2)` | 32〜36、39 |
| ESP32-S3 | `NeoPixel(Pin(48), 1)` | 1〜10 |

- **どのボードも3.3Vです。** 5Vの信号をピンにつなぐと壊れます。
- ESP32の34〜39は入力だけに使えます。
- ESP32-S3のLEDは色が変わるLEDです。基板の版によっては48番ではなく38番につながっています。LEDのない基板もあります。
- Raspberry Pi Pico 2（RP2350）は、まだ対応していません。

## 最初の書き込み

エディタの上の **ボード** で名前を選び、**⚡ 書き込み・Wi-Fi** → **書き込む** を押します。

- **Pico / Pico W**：BOOTSELボタンを押したままUSBでつなぎ、ボタンを離します。2回目からはボタンは要りません。
- **ESP32 / ESP32-S3**：そのままつなぎます。始まらないときは、BOOTを押したままRST（EN）を1回押し、BOOTを離します。

## 同時に動かす（並行プログラミング）

おすすめは `asyncio` です。`await` で待っている間に、ほかの仕事が進みます。

```python
import asyncio

async def count(name, ms, times):
    for i in range(times):
        print(name, i)
        await asyncio.sleep_ms(ms)

async def main():
    await asyncio.gather(count("速い", 300, 10), count("ゆっくり", 1000, 3))

asyncio.run(main())
```

`await` のところで交代するので、`time.sleep()` や長い計算の間は、ほかの仕事も止まります。

待たずに計算を続けたいときは `_thread` を使います。

```python
import _thread

def work():
    for i in range(3):
        print("別の仕事", i)

_thread.start_new_thread(work, ())
```

- Picoで増やせるスレッドは1つです。2つ目のコアで本当に同時に動きます。
- ESP32ではいくつも作れます。短い時間ずつ交代で進みます。
- 同じ変数を両方から変えるときは `_thread.allocate_lock()` を使います。
- **停止** を押すと、増やしたスレッドも止まります。プログラムの最後まで来ても、スレッドが残っていれば終わるのを待ちます。

## 使えるもの

中身は[MicroPython](https://docs.micropython.org/en/v1.30.0/)です。f文字列、`with`、クラス、`lambda`、`input()` などが使えます。UnoOSが足しているのは次のものです。

| | |
|---|---|
| `sensor` | `dht11(pin)`、`dht22(pin)`、`distance(trig, echo)` |
| `music` | `play(pin, "C4 D4 E4:2")`、`tone(pin, 高さ, ミリ秒)`、`stop()` |
| `servo` | `Servo(pin)` の `write(角度)`、`detach()` |
| `wifi` | `connect()` で、登録したWi-Fiにつなぐ（無線のあるボード） |
| `webserver` | `Server(80)` の `route(場所, 関数)`、`run()` |

UNOのプログラムをそのまま動かせないことがあります。よく変わるのは次の点です。

| UNO | PicoとESP32 |
|---|---|
| `Pin(13)` | 上の表のLEDの番号 |
| `from machine import Servo` | `from servo import Servo` |
| `ADC(14)`、`PWM(9)` | `ADC(Pin(26))`、`PWM(Pin(15), freq=1000)` |
| `NeoPixel(6, 8)`、`fill(赤, 緑, 青)` | `NeoPixel(Pin(6), 8)`、`fill((赤, 緑, 青))` |
| `import matrix` | 基板にLEDの画面がないため、使えません |
| `wifi.active(True)` と `wifi.connect()` | `import wifi` と `wifi.connect()` |
| `time.sync()` | `import ntptime` と `ntptime.settime()`（世界標準時） |

## ボードの中のファイル

ファイルは `/home` に入ります。シリアル画面や `unossh` から、UNOと同じコマンドで操作できます。

- UnoOSで扱えるファイルは120個、1つ16 KBまでです。Pythonのプログラムからは、もっと大きなファイルも読み書きできます。
- 自分で作った `.py` を `/home` に置くと、`import` できます。
- 「ボードに保存」したプログラムは `/home/main.py` です。次に電源を入れると自動で動きます。

## 大きさの上限

| | |
|---|---|
| 1つのプログラム | 16,000バイト、1行500バイト |
| Pythonが使えるメモリー | およそ Pico 190 KB、Pico W 150 KB、ESP32 100 KB（無線を使うと減ります） |

メモリーがいっぱいになったプログラムは `MemoryError` で止まり、変数を消してから次の入力を待ちます。

## 自分でビルドする

MicroPython v1.30.0 を使います。Picoには arm-none-eabi-gcc とCMake、ESP32には有効にしたESP-IDF v5.5.1 が必要です。

```sh
git clone -b v1.30.0 --depth 1 https://github.com/micropython/micropython.git ../micropython
python3 tools/build_micropython.py --micropython ../micropython pico pico-w esp32 esp32-s3
python3 tools/build_app.py --boards build/boards
```

結果は `build/boards` に入ります。パソコン上の試験は `make test-micropython` です。
