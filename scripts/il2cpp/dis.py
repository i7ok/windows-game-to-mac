"""Disassemble IL2CPP methods by name, with call targets named (mingw objdump, Intel syntax).

    python3 -I dis.py GAME_DIR SYMS 'Namespace.Class::Method' ...

SYMS comes from `meta.py GAME_DIR symbols SYMS`. Reading the output: `this` arrives in rcx, the first
argument in rdx; fields are [reg+offset] (an object starts with 16 bytes of header, so a MonoBehaviour's
own fields begin at 0x18 or after its base class's); calls named like UnityEngine.GameObject::SetActive
or UnityEngine.UI.Image::set_sprite tell what a method does. Unnamed targets are IL2CPP runtime helpers
(class init, write barrier, null/cast exceptions). A `data rva` that is an unused metadata-usage slot is
decoded: `= "text"` for a string literal (PlayerPrefs keys, log formats), `= method Class::Name` for a
MethodInfo (a delegate or signal handler being made).
"""
import bisect
import glob
import re
import struct
import subprocess
import sys

game, symfile = sys.argv[1], sys.argv[2]
dll = game + "/GameAssembly.dll"
pe = open(dll, "rb").read()
imagebase = struct.unpack_from("<Q", pe, struct.unpack_from("<I", pe, 0x3C)[0] + 24 + 24)[0]
peoff = struct.unpack_from("<I", pe, 0x3C)[0]
sections = []
for k in range(struct.unpack_from("<H", pe, peoff + 6)[0]):
    o = peoff + 24 + struct.unpack_from("<H", pe, peoff + 20)[0] + 40 * k
    vs, va, rs, ro = struct.unpack_from("<IIII", pe, o + 8)
    sections.append((va, max(vs, rs), ro, rs))
meta = open(glob.glob(glob.escape(game) + "/*_Data/il2cpp_data/Metadata/global-metadata.dat")[0], "rb").read()
msec = [struct.unpack_from("<Ii", meta, 8 + 8 * i) for i in range(31)]


def mstr(idx):
    o = msec[2][0] + idx
    return meta[o:meta.index(b"\0", o)].decode("utf-8", "replace")


def slot(rva):
    """An unused metadata-usage slot holds (usage << 29) | (index << 1) | 1 until the runtime fills it."""
    for va, size, ro, rs in sections:
        if va <= rva < va + size and rva - va + 8 <= rs:
            v = struct.unpack_from("<Q", pe, ro + rva - va)[0]
            break
    else:
        return ""
    if not v & 1 or v >> 32:
        return ""
    usage, idx = (v >> 29) & 7, (v & 0x1FFFFFFF) >> 1
    try:
        if usage == 5:
            n, d = struct.unpack_from("<Ii", meta, msec[0][0] + 8 * idx)
            return '   = "%s"' % meta[msec[1][0] + d:msec[1][0] + d + n].decode("utf-8", "replace")
        if usage == 3:
            name, decl = struct.unpack_from("<2i", meta, msec[5][0] + 36 * idx)
            return "   = method %s::%s" % (mstr(struct.unpack_from("<i", meta, msec[19][0] + 88 * decl)[0]), mstr(name))
    except (struct.error, ValueError):
        pass
    return ""


syms = sorted((int(rva, 16), name) for rva, name in (line.rstrip("\n").split(" ", 1) for line in open(symfile)))
addrs = [a for a, _ in syms]
byname = {}
for a, n in syms:
    byname.setdefault(n, []).append(a)


def name_of(rva):
    i = bisect.bisect_right(addrs, rva) - 1
    if i < 0:
        return ""
    a, n = syms[i]
    return n if a == rva else "%s+%x" % (n, rva - a)


for want in sys.argv[3:]:
    for start in byname.get(want, []):
        i = bisect.bisect_right(addrs, start)
        end = min(addrs[i] if i < len(addrs) else start + 0x400, start + 0x1000)
        print("=" * 20, want, "rva %x, %#x bytes" % (start, end - start))
        out = subprocess.run(["x86_64-w64-mingw32-objdump", "-d", "--no-show-raw-insn", "-M", "intel",
                              "--start-address=%#x" % (imagebase + start), "--stop-address=%#x" % (imagebase + end),
                              dll], capture_output=True, text=True).stdout
        for line in out.splitlines():
            m = re.match(r"\s*([0-9a-f]+):\s+(.*)", line)
            if not m:
                continue
            text, note = re.sub(r"<[^>]*>", "", m.group(2)).strip(), ""
            t = re.search(r"(call|jmp|j\w+)\s+0x([0-9a-f]+)", text)
            if t:
                note = "   ; " + name_of(int(t.group(2), 16) - imagebase)
            r = re.search(r"\[rip\+0x[0-9a-f]+\]\s*#\s*0x([0-9a-f]+)", text)
            if r:
                note += "   ; data rva %x" % (int(r.group(1), 16) - imagebase) + slot(int(r.group(1), 16) - imagebase)
            print("  %x: %s%s" % (int(m.group(1), 16) - imagebase, text, note))
