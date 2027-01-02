"""Pack fixed ASCII diagnostics in the pinned, assembled UnoVM only."""
from collections import Counter
import re

from pack_messages import literal

CALL = re.compile(r'\b(fail|failed|failure|bad)\("([\x20-\x21\x23-\x5b\x5d-\x7e]{5,79})"\)')


def dictionary(messages):
    streams = {s: s.encode('ascii') for s in sorted(messages)}
    words = []
    for index in range(128):
        counts = Counter()
        for data in streams.values():
            for run in re.findall(rb'[\x20-\x7e]+', data):
                for i in range(len(run)):
                    for j in range(i+2, min(i+20, len(run))+1):
                        counts[run[i:j]] += 1

        def saved(word):
            return (len(word)-1)*counts[word] - len(word) - 2

        if not counts:
            break
        word = max(counts, key=saved)
        if saved(word) <= 0:
            break
        words.append(word)
        token = bytes([128+index])
        streams = {s: data.replace(word, token) for s, data in streams.items()}
    return words, streams


def pack_errors(sketch):
    files = {p: p.read_text(encoding='utf8') for p in sorted(sketch.glob('Uno*.cpp'))}
    files[sketch/'PythonRuntime.h'] = (sketch/'PythonRuntime.h').read_text(encoding='utf8')
    messages = {m[2] for src in files.values() for m in CALL.finditer(src)}
    # Interrupt handling compares this literal directly, even under stack pressure.
    messages.discard("KeyboardInterrupt")
    words, streams = dictionary(messages)
    offsets = [0]
    for word in words:
        offsets.append(offsets[-1]+len(word))
    pool = bytearray()
    positions = {}
    for msg, data in streams.items():
        if len(data) >= len(msg):
            continue
        positions[msg] = len(pool)
        pool.extend(data + b'\0')

    if not positions:
        raise ValueError("no compressible UnoVM diagnostics")

    def replace(m):
        if m[2] not in positions:
            return m[0]
        return f'{m[1]}(unoErrors+{positions[m[2]]})'

    # Leave saved exception pointers intact through nested try/finally.
    # Expand only at the three consumers, for the lifetime of a full expression.
    consumers = {
        'UnoVM.cpp': ('classifyError(s)', 'classifyError(UnoDiagnostic().text(s))'),
        'UnoSyntax.cpp': ('str(message)', 'str(UnoDiagnostic().text(message))'),
        'PythonRuntime.h': ('host->print(vm.error()?vm.error():"unknown error")',
                            'host->print(UnoDiagnostic().text(vm.error()?vm.error():"unknown error"))'),
    }
    for path, src in files.items():
        updated = CALL.sub(replace, src)
        if path.name in consumers:
            original, replacement = consumers.pop(path.name)
            if updated.count(original) != 1:
                raise ValueError(f"unexpected diagnostic consumer in {path.name}")
            updated = updated.replace(original, replacement)
        if updated != src:
            path.write_text('#include "UnoDiagnostic.h"\n'+updated, encoding='utf8')
    if consumers:
        raise ValueError("missing UnoVM diagnostic consumers")
    (sketch/'UnoDiagnostic.h').write_text('''#pragma once
extern const char unoErrors[];
struct UnoDiagnostic {
  UnoDiagnostic() {} // Only the decoded prefix needs initialization.
  char data[80];
  const char* text(const char*);
};
''')
    (sketch/'UnoDiagnostic.cpp').write_text('''#include "UnoDiagnostic.h"
#include <stdint.h>
#include <string.h>
const char unoErrors[]=POOL;
const char* UnoDiagnostic::text(const char* p){
  // Dynamic raise strings can contain arbitrary bytes. Only decode pool addresses.
  if(uintptr_t(p)-uintptr_t(unoErrors)>=sizeof(unoErrors))return p;
  static const char words[]=WORDS;
  static const uint16_t offsets[]={OFFSETS};
  char* out=data;
  while(*p){
    unsigned c=(unsigned char)*p++;
    if(c<128)*out++=char(c);
    else{
      unsigned k=c-128,n=offsets[k+1]-offsets[k];
      memcpy(out,words+offsets[k],n);out+=n;
    }
  }
  *out=0;return data;
}
'''.replace('POOL', literal(pool)).replace('WORDS', literal(b''.join(words)))
        .replace('OFFSETS', ','.join(map(str, offsets))))
    return positions
