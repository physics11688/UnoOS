"""Byte pair dictionary with nine-bit tokens for generated read-only text."""
from collections import Counter


def pack9(tokens):
    out = bytearray()
    bits = value = 0
    for token in tokens:
        if not 0 <= token < 512:
            raise ValueError("token exceeds nine bits")
        value |= token << bits
        bits += 9
        while bits >= 8:
            out.append(value & 255)
            value >>= 8
            bits -= 8
    if bits:
        out.append(value)
    return bytes(out)


def encode(texts):
    # Token zero terminates a message. Pairs only refer to earlier tokens.
    data = [s.encode("utf-8") for s in texts]
    alphabet = bytes(sorted(set(b"".join(data))))
    if not alphabet or 0 in alphabet:
        raise ValueError("expected nonempty NUL-free text")
    codes = {v: i+1 for i, v in enumerate(alphabet)}
    streams = [[codes[b] for b in s] for s in data]
    pairs = []
    depth = [0] * (len(alphabet)+1)
    while len(depth) < 512:
        count = Counter(pair for s in streams for pair in zip(s, s[1:]))
        # While expanding left, only the right child remains pending.
        best = next((p for p, n in count.most_common()
                     if n > 2 and depth[p[0]] < 8), None)
        if best is None:
            break
        a, b = best
        token = len(depth)
        for i, stream in enumerate(streams):
            out = []
            for x in stream:
                if x == b and out and out[-1] == a:
                    out[-1] = token
                else:
                    out.append(x)
            streams[i] = out
        pairs.extend(best)
        depth.append(max(depth[a]+1, depth[b]))
    return alphabet, pack9(pairs), [pack9(s+[0]) for s in streams]
