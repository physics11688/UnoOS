"""Compress literal HAL messages in the assembled sketch only."""
import ast
import collections
import re

CALL = re.compile(r'\bh\.output\(\s*((?:"(?:[^"\\]|\\.)*"\s*)+)\)')
STATUS = re.compile(r'\bUNO_STATUS\(("[^"]*")\)')
MARK = 0xe000


def message(match):
    return ast.literal_eval('(' + match[1] + ')')


def encode(texts):
    # Use private markers during substitution. At UTF-8 character boundaries
    # continuation bytes are unused, so 64 tokens need no escape character.
    current = list(texts)
    if any('\0' in t or any(MARK <= ord(c) < MARK+64 for c in t) for t in texts):
        raise ValueError("reserved character in HAL message")
    words = []
    for index in range(64):
        freq = collections.Counter()
        for text in current:
            for i in range(len(text)):
                for j in range(i+1, min(len(text), i+12)+1):
                    if MARK <= ord(text[j-1]) < MARK+64:
                        break
                    freq[text[i:j]] += 1

        def saving(word):
            size = len(word.encode())
            return (size-1)*freq[word] - size - 2

        if not freq:
            break
        best = max(freq, key=saving)
        if saving(best) <= 0:
            break
        words.append(best.encode())
        current = [t.replace(best, chr(MARK+index)) for t in current]

    result = {}
    for original, text in zip(texts, current):
        result[original] = b''.join(bytes([128+ord(c)-MARK]) if MARK <= ord(c) < MARK+64
                                    else c.encode() for c in text)
        restored = bytearray()
        remaining = 0
        for b in result[original]:
            if 128 <= b < 192 and remaining == 0:
                restored.extend(words[b-128])
                remaining = 0
            else:
                restored.append(b)
                remaining = remaining-1 if 128 <= b < 192 else (b >= 192)+(b >= 224)+(b >= 240)
        if restored != original.encode():
            raise ValueError("message failed to round trip")
    return words, result


def literal(data):
    return '"' + ''.join('\\%03o' % b for b in data) + '"'


def pack(sketch):
    files = {p: p.read_text(encoding='utf8') for p in sorted(sketch.glob('*.cpp'))}
    statuses = {message(m) for m in STATUS.finditer(files[sketch/'editor.cpp'])}
    if any(len(t.encode()) >= 256 for t in statuses):
        raise ValueError("editor status exceeds decode buffer")
    texts = sorted(statuses | {message(m) for src in files.values() for m in CALL.finditer(src)
                               if not m[1].isascii()})
    words, encoded = encode(texts)
    if not words:
        return

    def replace(m):
        if m[1].isascii():
            return m[0]
        return 'packedOutput(h,' + literal(encoded[message(m)]) + ')'

    for path, src in files.items():
        changed = CALL.sub(replace, src)
        if path.name == 'editor.cpp':
            changed = STATUS.sub(lambda m: literal(encoded[message(m)]), changed)
            changed = '#define UNOOS_PACKED_STATUS 1\n' + changed
        if changed != src:
            path.write_text('#include "UnoMessages.h"\n' + changed, encoding='utf8')
    (sketch/'UnoMessages.h').write_text(
        '#pragma once\nnamespace uno { struct HAL; void packedChunk(const char*&,char*,unsigned); void packedOutput(HAL&,const char*); }\n')
    offsets = [0]
    for word in words:
        offsets.append(offsets[-1]+len(word))
    decoder = """
#include "kernel.h"
#include "UnoMessages.h"
#include <string.h>
namespace uno {
void packedChunk(const char*& p,char* buf,unsigned capacity){
 static const char words[]=WORDS;
 static const uint16_t offsets[]={OFFSETS};
 unsigned used=0;
 while(*p){
  const char* data=p;
  unsigned c=(unsigned char)*p,n;
  if(c>=128 && c<192){
   unsigned k=c-128;
   data=words+offsets[k];n=offsets[k+1]-offsets[k];
  }else{
   n=utf8::length(c);if(!n){++p;break;}
  }
  if(used+n>=capacity)break;
  p+=(data==p?n:1);
  memcpy(buf+used,data,n);used+=n;
 }
 buf[used]=0;
}
void packedOutput(HAL& h,const char* p){
 char buf[64]; // One token is at most 12 four-byte characters.
 while(*p){packedChunk(p,buf,sizeof(buf));h.output(buf);}
}
}
"""
    (sketch/'UnoMessages.cpp').write_text(decoder.replace('WORDS', literal(b''.join(words)))
                                         .replace('OFFSETS', ','.join(map(str, offsets))))
