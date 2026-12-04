"""Who calls a method: every direct call/jmp (E8/E9 rel32) to it in GameAssembly.dll's code.

    python3 -I callers.py GAME_DIR SYMS 'NAME_REGEX' ...

SYMS comes from `meta.py GAME_DIR symbols SYMS`. Example: who hides the cursor?
    callers.py "$G" syms.txt '^UnityEngine\\.Cursor::(set_visible|SetCursor|set_lockState)$'
Calls through vtables, delegates and Unity's own messages (Awake, Update...) are not direct, so a
method missing here may still run; a hit names the calling method and the offset inside it.
"""
import bisect
import re
import struct
import sys

game, symfile = sys.argv[1], sys.argv[2]
pe = open(game + "/GameAssembly.dll", "rb").read()
peoff = struct.unpack_from("<I", pe, 0x3C)[0]
nsec = struct.unpack_from("<H", pe, peoff + 6)[0]
optsz = struct.unpack_from("<H", pe, peoff + 20)[0]
o = peoff + 24 + optsz
code = []
for _ in range(nsec):
    vs, va, rs, ro = struct.unpack_from("<IIII", pe, o + 8)
    if struct.unpack_from("<I", pe, o + 36)[0] & 0x20000000:   # IMAGE_SCN_MEM_EXECUTE
        code.append((va, ro, min(vs, rs)))
    o += 40

syms = sorted((int(rva, 16), name) for rva, name in (line.rstrip("\n").split(" ", 1) for line in open(symfile)))
addrs = [a for a, _ in syms]


def owner(rva):
    i = bisect.bisect_right(addrs, rva) - 1
    return "%s+%x" % (syms[i][1], rva - syms[i][0]) if i >= 0 else "?"


targets = {a: n for rx in sys.argv[3:] for a, n in syms if re.search(rx, n)}
print("targets:", ", ".join("%08x %s" % (a, n) for a, n in sorted(targets.items())) or "none")
for va, ro, size in code:
    blob = pe[ro:ro + size]
    for m in re.finditer(b"[\xe8\xe9]", blob):
        i = m.start()
        if i + 5 > len(blob):
            break
        t = va + i + 5 + struct.unpack_from("<i", blob, i + 1)[0]
        if t in targets:
            print("%08x %s %s -> %s" % (va + i, "call" if blob[i] == 0xE8 else "jmp ", owner(va + i), targets[t]))
