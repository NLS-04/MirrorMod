"""Scan every ZHMModSDK PATTERN_* macro against a HITMAN3.exe on disk.

Mirrors ProcessUtils::SearchPattern: scans the mapped image from the module base
for OptionalHeader.SizeOfCode bytes and takes the FIRST match.
Reports patterns that are not found, ambiguous (more than one match) or whose
first match fails the SDK's sanity check (E8 call / 48 REX prefix).

Usage: python -I scan_sdk_patterns.py <sdk_src_dir> <HITMAN3.exe> [out.json]
  sdk_src_dir: a checkout of https://github.com/OrfeasZ/ZHMModSDK (the DevPkg has no sources)
"""
import json, re, struct, sys, pathlib, ast

sdk, exe = pathlib.Path(sys.argv[1]), pathlib.Path(sys.argv[2])
out = sys.argv[3] if len(sys.argv) > 3 else None

# ---- map PE image ----
raw = exe.read_bytes()
e_lfanew = struct.unpack_from("<I", raw, 0x3C)[0]
nsec = struct.unpack_from("<H", raw, e_lfanew + 6)[0]
optsz = struct.unpack_from("<H", raw, e_lfanew + 20)[0]
opt = e_lfanew + 24
size_of_code = struct.unpack_from("<I", raw, opt + 4)[0]
image_base = struct.unpack_from("<Q", raw, opt + 24)[0]
size_of_image = struct.unpack_from("<I", raw, opt + 56)[0]
img = bytearray(size_of_image)
hdr_size = struct.unpack_from("<I", raw, opt + 60)[0]
img[:hdr_size] = raw[:hdr_size]
sec = opt + optsz
sections = []
for i in range(nsec):
    o = sec + i * 40
    name = raw[o:o + 8].rstrip(b"\0").decode(errors="replace")
    vsize, va, rsize, rptr = struct.unpack_from("<IIII", raw, o + 8)
    n = min(vsize, rsize) if vsize else rsize
    img[va:va + n] = raw[rptr:rptr + n]
    sections.append((name, va, vsize))
img = bytes(img)
scan = img[:size_of_code]

# ---- parse macros ----
macro_re = re.compile(r"\b(PATTERN_(?:HOOK|VTABLE_HOOK|CALL_HOOK|RELATIVE_CALL_HOOK|FUNCTION|RELATIVE_FUNCTION|VTABLE_FUNCTION|RELATIVE_GLOBAL))\s*\(")
str_re = re.compile(r'"((?:[^"\\]|\\.)*)"')

def c_bytes(lits):
    s = "".join(lits)
    return ast.literal_eval('b"' + s + '"')

def parse_args(text, start):
    depth, i, args, cur = 1, start, [], ""
    in_str = False
    while depth:
        c = text[i]
        if in_str:
            cur += c
            if c == "\\":
                cur += text[i + 1]; i += 1
            elif c == '"':
                in_str = False
        elif c == '"':
            in_str = True; cur += c
        elif c in "(<":
            depth += 1; cur += c
        elif c in ")>":
            depth -= 1
            if depth: cur += c
        elif c == "," and depth == 1:
            args.append(cur.strip()); cur = ""
        else:
            cur += c
        i += 1
    args.append(cur.strip())
    return args

entries = []
for f in ["Hooks.cpp", "Functions.cpp", "Globals.cpp"]:
    text = (sdk / "ZHMModSDK" / "Src" / f).read_text(encoding="utf-8", errors="replace")
    # blank out comments but keep newlines/offsets
    text = re.sub(r"/\*.*?\*/|//[^\n]*", lambda m: re.sub(r"[^\n]", " ", m.group(0)), text, flags=re.S)
    for m in macro_re.finditer(text):
        kind = m.group(1)
        if text[:m.start()].rstrip().endswith("#define"):
            continue
        args = parse_args(text, m.end())
        pat = c_bytes(str_re.findall(args[0]))
        mask = c_bytes(str_re.findall(args[1])).decode()
        if kind == "PATTERN_RELATIVE_GLOBAL":
            name = args[4]; extra = int(args[2], 0)
        elif kind in ("PATTERN_VTABLE_HOOK", "PATTERN_VTABLE_FUNCTION"):
            name = args[3]; extra = int(args[2], 0)
        else:
            name = args[2]; extra = None
        line = text.count("\n", 0, m.start()) + 1
        entries.append(dict(file=f, line=line, kind=kind, name=name, pattern=pat, mask=mask, extra=extra))

# ---- scan (anchor on longest literal run for speed) ----
def find_all(pat, mask, limit=50):
    runs, cur = [], None
    for i, c in enumerate(mask):
        if c == "x":
            cur = [i, i + 1] if cur is None else [cur[0], i + 1]
        else:
            if cur: runs.append(cur); cur = None
    if cur: runs.append(cur)
    a, b = max(runs, key=lambda r: r[1] - r[0])
    anchor = pat[a:b]
    hits, pos = [], scan.find(anchor)
    while pos != -1 and len(hits) < limit:
        s = pos - a
        if 0 <= s <= len(scan) - len(mask) and all(mask[k] == "?" or scan[s + k] == pat[k] for k in range(len(mask))):
            hits.append(s)
        pos = scan.find(anchor, pos + 1)
    return sorted(hits)

def rel32(addr):
    return struct.unpack_from("<i", img, addr)[0]

results = []
for e in entries:
    hits = find_all(e["pattern"], e["mask"])
    r = dict(file=e["file"], line=e["line"], kind=e["kind"], name=e["name"], matches=len(hits),
             first_rva=hex(hits[0]) if hits else None, all_rvas=[hex(h) for h in hits[:10]], problem=None, target_rva=None)
    if not hits:
        r["problem"] = "NOT FOUND"
    else:
        t = hits[0]
        k = e["kind"]
        try:
            if k in ("PATTERN_CALL_HOOK", "PATTERN_RELATIVE_CALL_HOOK", "PATTERN_RELATIVE_FUNCTION"):
                if img[t] != 0xE8:
                    r["problem"] = f"expected E8 got {img[t]:02X}"
                else:
                    r["target_rva"] = hex(t + 5 + rel32(t + 1))
            elif k in ("PATTERN_VTABLE_HOOK", "PATTERN_VTABLE_FUNCTION"):
                if img[t] != 0x48:
                    r["problem"] = f"expected REX 48 got {img[t]:02X}"
                else:
                    vt = t + 7 + rel32(t + 3)
                    fn = struct.unpack_from("<Q", img, vt + 8 * e["extra"])[0]
                    r["target_rva"] = hex(fn - image_base) if fn >= image_base else hex(fn)
            elif k == "PATTERN_RELATIVE_GLOBAL":
                p = t + e["extra"]
                r["target_rva"] = hex(p + 4 + rel32(p))
            else:
                r["target_rva"] = hex(t)
        except Exception as ex:
            r["problem"] = f"deref failed: {ex}"
        if len(hits) > 1 and not r["problem"]:
            r["problem"] = f"AMBIGUOUS ({len(hits)} matches, first used)"
    results.append(r)

bad = [r for r in results if r["problem"]]
print(f"SizeOfCode=0x{size_of_code:x} ImageBase=0x{image_base:x} sections={[s[0] for s in sections]}")
print(f"{len(results)} patterns, {len(bad)} with problems")
for r in bad:
    print(f"  [{r['problem']}] {r['kind']} {r['name']}  ({r['file']}:{r['line']}) rvas={r['all_rvas'][:4]}")
if out:
    pathlib.Path(out).write_text(json.dumps(results, indent=1))
