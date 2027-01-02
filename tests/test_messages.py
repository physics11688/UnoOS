"""Compare every packed message with its C++ literal on the fake board."""
from pathlib import Path
import subprocess
import sys
import tempfile

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from build_integrated import assemble
from pack_messages import CALL, STATUS, encode, literal, message, pack
from pack_errors import pack_errors

python = Path(sys.argv[1]).resolve()
with tempfile.TemporaryDirectory() as temp:
    sketch = assemble(python, Path(temp)/"UnoOSPython")
    calls = [m for p in sorted(sketch.glob("*.cpp"))
             for m in CALL.finditer(p.read_text(encoding="utf8")) if not m[1].isascii()]
    statuses = list(STATUS.finditer((sketch/'editor.cpp').read_text(encoding="utf8")))
    assert statuses
    calls.extend(statuses)
    texts = sorted({message(m) for m in calls})
    _, table = encode(texts)
    pack(sketch)
    checks = ['Serial.tx.clear(); uno::packedOutput(board,' + literal(table[message(m)]) +
              '); assert(Serial.tx == (' + m[1] + '));' for m in calls]
    checks.extend('{char buf[256]; const char* s='+literal(table[message(m)])+
                  '; uno::packedChunk(s,buf,sizeof(buf));assert(!*s && !strcmp(buf,'+m[1]+'));}'
                  for m in statuses)
    assert checks
    positions = pack_errors(sketch)
    assert positions and 'KeyboardInterrupt' not in positions
    checks.append('const char dynamic[]="raised by user"; assert(UnoDiagnostic().text(dynamic)==dynamic);')
    checks.extend(f'assert(!strcmp(UnoDiagnostic().text(unoErrors+{pos}),{literal(msg.encode())}));'
                  for msg, pos in positions.items())
    print(len(positions), "packed diagnostics", flush=True)
    test = (ROOT/"tests/test_integrated.cpp").read_text(encoding="utf8")
    test = test.replace("../integration/", "").replace("int main(){",
        '#include "UnoDiagnostic.h"\n#include "UnoMessages.h"\nint main(){\n' + '\n'.join(checks) + '\nSerial.tx.clear();\n')
    (sketch/"check.cpp").write_text(test, encoding="utf8")
    exe = Path(temp)/"check"
    subprocess.run(["g++", "-std=c++17", "-O2", "-DUNOPYTHON_R4_COMPACT=1",
                    '-DUNOOS_PROGRAM_FLASH="flash_fake.h"', "-DUNOPYTHON_RADIO=0",
                    "-DUNOPYTHON_SMALL_MATH=1", "-I", sketch, "-I", ROOT/"tests", "-I", python/"tests/stubs",
                    *sketch.glob("*.cpp"), "-o", exe], check=True)
    subprocess.run([exe], check=True)
    print(len(texts), "distinct messages match")
