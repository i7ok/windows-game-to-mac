"""Read an IL2CPP game's code map: global-metadata.dat (v31) plus method addresses in GameAssembly.dll.

    python3 -I meta.py GAME_DIR find REGEX       types whose full name matches: fields, methods, RVAs
    python3 -I meta.py GAME_DIR symbols OUT.txt  "rva Namespace.Class::Method" for every method with
                                                  code (input of callers.py and dis.py)

GAME_DIR is the folder with GameAssembly.dll and <Game>_Data. Written for metadata v31 (Unity 2022.3
and Unity 6); other versions need the record sizes checked. Field offsets are not computed (they live
in the binary): read them from the code (dis.py) or ask the running game (il2cpp_field_get_offset).
Method addresses come from the image's Il2CppCodeGenModule, found by its moduleName pointer.
"""
import glob
import re
import struct
import sys

game = sys.argv[1]
found = glob.glob(glob.escape(game) + "/*_Data/il2cpp_data/Metadata/global-metadata.dat")
if not found:
    sys.exit("no <Game>_Data/il2cpp_data/Metadata/global-metadata.dat under " + game)
meta = open(found[0], "rb").read()
sanity, version = struct.unpack_from("<Ii", meta, 0)
if sanity != 0xFAB11BAF:
    sys.exit("not IL2CPP metadata (or encrypted): sanity %#x" % sanity)
if version != 31:
    sys.exit("metadata v%d: this reader knows v31 only" % version)
sec = [struct.unpack_from("<Ii", meta, 8 + 8 * i) for i in range(31)]   # (offset, size) pairs
STRINGS, METHODS, PARAMS, FIELDS, TYPEDEFS, IMAGES = 2, 5, 10, 11, 19, 20


def s(idx):
    o = sec[STRINGS][0] + idx
    return meta[o:meta.index(b"\0", o)].decode("utf-8", "replace")


def table(i, size):
    off, total = sec[i]
    assert total % size == 0, (i, total, size)
    return [meta[off + k * size: off + (k + 1) * size] for k in range(total // size)]


images = []
for b in table(IMAGES, 40):
    name, asm, tstart, tcount = struct.unpack_from("<4i", b)
    images.append(dict(name=s(name), tstart=tstart, tcount=tcount))
types = []
for b in table(TYPEDEFS, 88):
    v = struct.unpack("<16i8H2I", b)
    # name, namespace, byval, declaring, parent, element, generic container, flags, field/method/event/
    # property/nested/interface/vtable/interface-offset starts, 8 counts, bitfield, token
    types.append(dict(name=s(v[0]), ns=s(v[1]), flags=v[7], fstart=v[8], mstart=v[9], mcount=v[16],
                      fcount=v[18], token=v[25]))
methods = [struct.unpack("<6iI4H", b) for b in table(METHODS, 36)]   # name, decl, ret, retparam, pstart, gc, token, flags, iflags, slot, pcount
fields = [struct.unpack("<3i", b) for b in table(FIELDS, 12)]        # name, type, token
params = [struct.unpack("<3i", b) for b in table(PARAMS, 12)]        # name, token, type
for im in images:
    for t in range(im["tstart"], im["tstart"] + im["tcount"]):
        types[t]["image"] = im["name"]


def fullname(t):
    return (types[t]["ns"] + "." if types[t]["ns"] else "") + types[t]["name"]


# --- GameAssembly.dll ---------------------------------------------------------------------------
pe = open(game + "/GameAssembly.dll", "rb").read()
peoff = struct.unpack_from("<I", pe, 0x3C)[0]
nsec = struct.unpack_from("<H", pe, peoff + 6)[0]
optsz = struct.unpack_from("<H", pe, peoff + 20)[0]
imagebase = struct.unpack_from("<Q", pe, peoff + 24 + 24)[0]
secs = []
o = peoff + 24 + optsz
for _ in range(nsec):
    vs, va, rs, ro = struct.unpack_from("<IIII", pe, o + 8)
    secs.append((va, vs, rs, ro))
    o += 40


def r2o(rva):
    for va, vs, rs, ro in secs:
        if va <= rva < va + min(vs, rs):
            return ro + rva - va
    return None


def o2r(off):
    for va, vs, rs, ro in secs:
        if ro <= off < ro + rs:
            return va + off - ro
    return None


module_cache = {}


def module_pointers(imname):
    """methodPointers of the Il2CppCodeGenModule {moduleName, methodPointerCount, methodPointers, ...}"""
    if imname in module_cache:
        return module_cache[imname]
    res = None
    for m in re.finditer(re.escape(imname.encode()) + b"\0", pe):
        rva = o2r(m.start())
        if (m.start() and pe[m.start() - 1] != 0) or rva is None:
            continue
        for p in re.finditer(re.escape(struct.pack("<Q", imagebase + rva)), pe):
            if p.start() % 8:
                continue
            cnt = struct.unpack_from("<I", pe, p.start() + 8)[0]
            ptrs = struct.unpack_from("<Q", pe, p.start() + 16)[0]
            if 0 < cnt < 500000 and imagebase < ptrs < imagebase + 0x10000000 and r2o(ptrs - imagebase):
                base = r2o(ptrs - imagebase)
                res = [struct.unpack_from("<Q", pe, base + 8 * i)[0] for i in range(cnt)]
                break
        if res:
            break
    module_cache[imname] = res
    return res


def method_rva(t, m):
    ptrs = module_pointers(types[t]["image"])
    rid = methods[m][6] & 0xFFFFFF
    if not ptrs or rid - 1 >= len(ptrs) or not ptrs[rid - 1]:
        return None
    return ptrs[rid - 1] - imagebase


def describe(t):
    ty = types[t]
    print("== %s  [%s] token %08x, %d fields, %d methods" % (fullname(t), ty["image"], ty["token"], ty["fcount"],
                                                         ty["mcount"]))
    for f in range(ty["fstart"], ty["fstart"] + ty["fcount"]):
        print("   field  %s (type index %d)" % (s(fields[f][0]), fields[f][1]))
    for m in range(ty["mstart"], ty["mstart"] + ty["mcount"]):
        name, flags, pstart, pcount = methods[m][0], methods[m][7], methods[m][4], methods[m][10]
        rva = method_rva(t, m)
        print("   method %-40s (%s) %s%s" % (s(name), ", ".join(s(params[pstart + k][0]) for k in range(pcount)),
                                            "rva %08x" % rva if rva else "no code", " static" if flags & 0x10 else ""))


if sys.argv[2] == "find":
    rx = re.compile(sys.argv[3])
    for t in range(len(types)):
        if rx.search(fullname(t)):
            describe(t)
elif sys.argv[2] == "symbols":
    with open(sys.argv[3], "w") as out:
        for t in range(len(types)):
            if not module_pointers(types[t]["image"]):
                continue
            for m in range(types[t]["mstart"], types[t]["mstart"] + types[t]["mcount"]):
                rva = method_rva(t, m)
                if rva:
                    out.write("%08x %s::%s\n" % (rva, fullname(t), s(methods[m][0])))
else:
    sys.exit(__doc__)
