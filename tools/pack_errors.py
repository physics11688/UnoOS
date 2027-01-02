"""Pack literal VM and shell diagnostics in the private integrated sketch only."""
from packed_text import encode
import re

# Only simple single ASCII literals passed directly to error functions.
# Leave dynamic messages (including raise()), escapes and Ctrl+C untouched.
CALL = re.compile(r'\b(fail|failed|failure|bad)\("([ -!#-\[\]-~]{6,79})"\)')


SHELL = re.compile(r'(?<![.>])\b(error)\("([ -!#-\[\]-~]{6,79})"\)')


def pack(sketch):
    files = {p: p.read_text(encoding="utf8") for p in sorted(sketch.glob("Uno*.cpp"))}
    for name in ("editor.cpp", "kernel.cpp", "learning.cpp", "runtime.cpp"):
        path = sketch / name
        files[path] = path.read_text(encoding="utf8")
    def pattern(path):
        return CALL if path.name.startswith("Uno") else SHELL
    messages = sorted({s for p, src in files.items() for _, s in pattern(p).findall(src)
                       if s != "KeyboardInterrupt"})
    if not messages:
        raise ValueError("No VM diagnostics found")
    alphabet, pairs, streams = encode(messages)
    offsets, pool = {}, bytearray()
    for s, b in zip(messages, streams):
        offsets[s] = len(pool)
        pool.extend(b)
    if len(pool) > 65535:
        raise ValueError("Shell diagnostic offset exceeds uint16_t")

    short_calls = "failedAt(uint16_t" in (sketch/"UnoVM.h").read_text(encoding="utf8")

    def substitute(m):
        name, msg = m.groups()
        if msg not in offsets:
            return m[0]
        if name == "error":
            return f"packedError({offsets[msg]})"
        if short_calls and name in ("fail", "failed", "failure"):
            return f"{name}At({offsets[msg]})"
        return f"{name}(reinterpret_cast<const char*>(unoMessages)+{offsets[msg]})"

    for path, src in files.items():
        new = pattern(path).sub(substitute, src)
        if new != src:
            path.write_text(new, encoding="utf8")
    kernel = sketch / "kernel.h"
    kernel.write_bytes(b"#define UNOOS_PACKED_ERRORS 1\n" + kernel.read_bytes())

    def array(b):
        return ",\n".join(",".join(map(str,b[i:i+24])) for i in range(0,len(b),24))
    # Only pointers into our own immutable pool are decoded. A user string
    # may contain any bytes, and nested finally must preserve earlier errors.
    body = """#include "UiReader.h"
static const uint8_t alphabet[] = {@ALPHABET@};
extern const signed char unoMessages[];
const signed char unoMessages[] = {
@POOL@
};
static const uint8_t pairs[] = {
@PAIRS@
};
const char* unoExplain(const char* msg, char (&out)[80]) {
  if(!msg || uintptr_t(msg)-uintptr_t(unoMessages)>=sizeof unoMessages) return msg;
  char* dst=out;
  auto src=reinterpret_cast<const uint8_t*>(msg);
  uint16_t pending[8];
  unsigned index=0,depth=0;
  for(;;){
    unsigned token=depth?pending[--depth]:uno::token9(src,index++);
    if(!token)break;
    while(token>sizeof alphabet){
      const unsigned i=2*(token-sizeof(alphabet)-1);
      pending[depth++]=uno::token9(pairs,i+1);
      token=uno::token9(pairs,i);
    }
    if(dst==out+79)return "invalid diagnostic";
    *dst++=char(alphabet[token-1]);
  }
  *dst=0;
  return out;
}
"""
    body = body.replace("@POOL@",array([x if x<128 else x-256 for x in pool]))
    body = body.replace("@PAIRS@",array(pairs)).replace("@ALPHABET@",array(alphabet))
    (sketch/"PackedErrors.cpp").write_text(body, encoding="utf8")
    print(f"Packed {len(messages)} diagnostics: {sum(len(s)+1 for s in messages)} -> {len(pool)+len(pairs)+len(alphabet)} bytes")
