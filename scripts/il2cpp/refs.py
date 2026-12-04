"""Who uses a method, an icall or an address as a value: code with rip-relative references to it.

    python3 -I refs.py GAME_DIR SYMS method NAME [CLASS]   code that takes NAME's MethodInfo, i.e. makes it a
                                                           delegate or signal handler (its metadata-usage slot)
    python3 -I refs.py GAME_DIR SYMS icall 'UnityEngine.Screen::set_fullScreen(System.Boolean)'
                                                           code that resolves this internal call; small icall
                                                           wrappers are inlined, so callers.py misses them
    python3 -I refs.py GAME_DIR SYMS rva HEX ...           any data or code address

SYMS comes from `meta.py GAME_DIR symbols SYMS`. Each hit names the method and the offset of the
reference; read it with dis.py. A slot hit inside a method only initializes the slot at the method's start
(`lea rcx, slot; call …`); the method that does so is still the one using it. Generic methods take
MethodInfos through other tables (method refs) and are not found this way.
"""
import bisect
import glob
import re
import struct
import sys

game, symfile, mode, args = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4:]
pe = open(game + "/GameAssembly.dll", "rb").read()
peoff = struct.unpack_from("<I", pe, 0x3C)[0]
nsec = struct.unpack_from("<H", pe, peoff + 6)[0]
optsz = struct.unpack_from("<H", pe, peoff + 20)[0]
sections = []   # (name, va, size, raw offset, raw size, executable)
o = peoff + 24 + optsz
for _ in range(nsec):
    vs, va, rs, ro = struct.unpack_from("<IIII", pe, o + 8)
    sections.append((pe[o:o + 8].rstrip(b"\0").decode(), va, max(vs, rs), ro, rs,
                     bool(struct.unpack_from("<I", pe, o + 36)[0] & 0x20000000)))
    o += 40

syms = sorted((int(rva, 16), name) for rva, name in (line.rstrip("\n").split(" ", 1) for line in open(symfile)))
addrs = [a for a, _ in syms]


def owner(rva):
    i = bisect.bisect_right(addrs, rva) - 1
    return "%s+%x" % (syms[i][1], rva - syms[i][0]) if i >= 0 else "(runtime code)"


targets = {}
if mode == "rva":
    targets = {int(x, 16): "rva %s" % x for x in args}
elif mode == "icall":
    needle = args[0].encode() + b"\0"
    for name, va, size, ro, rs, ex in sections:
        if ex:
            continue
        for m in re.finditer(re.escape(needle), pe[ro:ro + rs]):
            targets[va + m.start()] = "icall name %s" % args[0]
elif mode == "method":
    meta = open(glob.glob(glob.escape(game) + "/*_Data/il2cpp_data/Metadata/global-metadata.dat")[0], "rb").read()
    sec = [struct.unpack_from("<Ii", meta, 8 + 8 * i) for i in range(31)]

    def s(idx):
        o = sec[2][0] + idx
        return meta[o:meta.index(b"\0", o)].decode("utf-8", "replace")

    want = {}
    for i in range(sec[5][1] // 36):
        v = struct.unpack_from("<6iI4H", meta, sec[5][0] + 36 * i)
        if s(v[0]) != args[0]:
            continue
        cls = s(struct.unpack_from("<i", meta, sec[19][0] + 88 * v[1])[0])
        if len(args) > 1 and cls != args[1]:
            continue
        want[(3 << 29) | (i << 1) | 1] = "%s::%s" % (cls, args[0])
    for name, va, size, ro, rs, ex in sections:
        if name != ".data":
            continue
        for k in range(0, rs - 7, 8):
            q = struct.unpack_from("<Q", pe, ro + k)[0]
            if q in want:
                targets[va + k] = "slot of %s" % want[q]
else:
    sys.exit("mode: method, icall or rva")
print("targets:", ", ".join("%x %s" % t for t in sorted(targets.items())) or "none")

# rip-relative operand: a ModRM byte with mod=00 rm=101, a disp32, then 0, 1 or 4 bytes of immediate
for name, va, size, ro, rs, ex in sections:
    if not ex:
        continue
    blob = pe[ro:ro + rs]
    for m in re.finditer(rb"[\x05\x0d\x15\x1d\x25\x2d\x35\x3d]", blob):
        i = m.start()
        if i + 5 > len(blob):
            break
        disp = struct.unpack_from("<i", blob, i + 1)[0]
        for imm in (0, 1, 4):
            t = va + i + 5 + imm + disp
            if t in targets:
                print("%08x %s -> %s" % (va + i, owner(va + i), targets[t]))
                break
