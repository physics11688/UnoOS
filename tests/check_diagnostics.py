"""Generate a host-only exhaustive decoder check after --assemble-only."""
from pathlib import Path
import json
import sys

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
from pack_errors import CALL, SHELL

vm = Path(sys.argv[1]) / "UnoPython"
messages = {s for p in vm.glob("Uno*.cpp")
            for _, s in CALL.findall(p.read_text(encoding="utf8"))}
messages.discard("KeyboardInterrupt")
for name in ("editor.cpp", "kernel.cpp", "learning.cpp", "runtime.cpp"):
    source = (root / "UnoOS" / name).read_text(encoding="utf8")
    messages.update(s for _, s in SHELL.findall(source))

print('''#include <cassert>
#include <cstring>
#include "PackedErrors.cpp"
int main(){
  const char* expected[] = {''')
for msg in sorted(messages):
    print("    " + json.dumps(msg) + ",")
print('''  };
  const char* p=reinterpret_cast<const char*>(unoMessages);
  const char* end=p+sizeof unoMessages;
  char buf[80];
  for(auto msg: expected){
    assert(p<end);
    assert(!strcmp(unoExplain(p,buf),msg));
    // Find the next byte-aligned message independently of the decoder.
    unsigned bit=0, token;
    do {
      token=0;
      for(int j=0;j<9;j++,bit++){
        assert(p+bit/8<end);
        token |= ((uint8_t(p[bit/8])>>(bit%8))&1u)<<j;
      }
    }while(token);
    p+=(bit+7)/8;
  }
  assert(p==end);
  const char* raw="入力エラー";
  assert(unoExplain(raw,buf)==raw);
  assert(!unoExplain(nullptr,buf));
}''')
