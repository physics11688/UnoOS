"""Pack literal VM and shell diagnostics in the private integrated sketch only."""
from collections import Counter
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
    data = [s.encode("ascii") for s in messages]
    pairs = bytearray()
    for code in range(128, 256):
        counts = Counter(b[i:i+2] for b in data for i in range(len(b)-1))
        pair, n = counts.most_common(1)[0]
        if n < 3:
            break
        pairs.extend(pair)
        data = [b.replace(pair, bytes([code])) for b in data]
    offsets, pool = {}, bytearray()
    depth = 1
    for s, b in zip(messages, data):
        check = bytearray()
        for code in b:
            pending = [code]
            while pending:
                t = pending.pop()
                if t < 128:
                    check.append(t)
                else:
                    i = (t-128)*2
                    pending.extend((pairs[i+1], pairs[i]))
                    depth = max(depth, len(pending))
        if check != s.encode("ascii"):
            raise ValueError(s)
        offsets[s] = len(pool)
        pool.extend(b)
        pool.append(0)
    if len(pool) > 65535:
        raise ValueError("Shell diagnostic offset exceeds uint16_t")

    def substitute(m):
        name, msg = m.groups()
        if msg not in offsets:
            return m[0]
        if name == "error":
            return f"packedError({offsets[msg]})"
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
    body = """#include <stdint.h>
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
  while(*msg){
    uint8_t pending[@DEPTH@], n=0;
    pending[n++]=uint8_t(*msg++);
    while(n){
      uint8_t c=pending[--n];
      if(c<128){if(dst==out+79) return "invalid diagnostic"; *dst++=char(c);}
      else{
        unsigned i=(c-128)*2;
        pending[n++]=pairs[i+1];pending[n++]=pairs[i];
      }
    }
  }
  *dst=0;
  return out;
}
"""
    body = body.replace("@POOL@",array([x if x<128 else x-256 for x in pool]))
    body = body.replace("@PAIRS@",array(pairs)).replace("@DEPTH@",str(depth))
    (sketch/"PackedErrors.cpp").write_text(body, encoding="utf8")
    print(f"Verified {len(messages)} diagnostics: {sum(len(s)+1 for s in messages)} -> {len(pool)+len(pairs)} bytes")
