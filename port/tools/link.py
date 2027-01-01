#!/usr/bin/env python3
"""
Binds the game's objects to each other as the PS1's linker script did: by address.

usage: link.py <decomp root> <file with the paths of the objects, one a line> <output dir>

The main program and its 30 overlays (gl_00 to gl_29, of which one or two are in
memory at a time) were linked one by one, at fixed addresses. Their sources know that:

 - The overlays share addresses, and so names: func_800DB274 is another function in
   each, and so may be a class or its methods. Here everything of an overlay gets
   the overlay's name before its own (gl_05|?Update@Boss@@UAEHXZ).
 - A source may call a function by another name than the one that it was written with:
   as the method of a class that only it knows, or as a C function that takes the object.
   Only the address is the same. It is in most names; symbols.txt has the others. When the
   two do not pass their arguments in the same way, a few instructions between them do.
 - The main program calls whatever overlay is loaded: those calls go through a table that
   nd_glue.cpp fills in when the game loads one.
 - Names for places inside of a variable.

It writes changed copies of the objects, linked.rsp with their paths, and calls.asm.
The variables of each overlay go into sections of their own, so that they can have their
first values again when it is loaded once more.
"""
import collections
import ctypes
import re
import struct
import sys
from pathlib import Path

from names import new_name, old_name, undecorate

OVERLAYS = [f"gl_{i:02d}" for i in range(30)]
ADDRESS = re.compile(r"(?:func|D|jtbl)_(80[0-9A-F]{6})(?![0-9A-F])")
EXTERNAL, STATIC, WEAK = 2, 3, 105
NARROW = {"short": "movsx", "signed char": "movsx", "char": "movsx", "unsigned short": "movzx", "unsigned char": "movzx",
          "bool": "movzx"}
# what is passed by value and is no single word: its words
SIZES = {"Vec3": 3, "SVec": 2, "SVECTOR": 2, "VECTOR": 4, "Matrix": 8, "MATRIX": 8, "double": 2}


# Places that the sources have in the middle of something else: overlay, source and symbol
PLACES = {
    0x800DB9C0: ("gl_04", "door", "table@"),
    0x800DBD30: ("gl_04", "lever", "nd_lever_ambience"),
    0x800DBD34: ("gl_04", "lever", "nd_lever_light"),
}


# Names of the next carriage, in its overlay: other ones have a text at the same address
# psx.dll has these with another name (libc.c)
OWN = "rand srand printf sprintf strcpy strncpy strcat strcmp strncmp strlen strchr".split()
CHOICES = {("gl_06", 0x800E3674): "gl_05", ("gl_08", 0x800E4488): "gl_07"}


def kind(name):
    """what a variable is made of, None if its name does not tell"""
    if name[0] != "?":
        return None
    b = ctypes.create_string_buffer(4096)
    undecorate(name.encode(), b, 4096, 0)
    text = re.sub(r"\b(struct|class|enum|union|const|static)\b|\[.*?\]|\*|\w+$", " ", b.value.decode())
    return " ".join(text.split())


class Symbol:
    __slots__ = ("name", "value", "section", "type", "storage", "index", "new")

    def __init__(self, name, value, section, type_, storage, index):
        self.name, self.value, self.section, self.type, self.storage, self.index = name, value, section, type_, storage, index
        self.new = None

    @property
    def defined(self):
        return self.section > 0 or (self.section == 0 and self.value > 0 and self.storage == EXTERNAL)


class Object:
    def __init__(self, path, target):
        self.path, self.target = path, target
        self.data = d = bytearray(path.read_bytes())
        machine, self.count, _, self.table, self.symbol_count = struct.unpack_from("<HHIII", d, 0)
        if machine != 0x14C:
            raise SystemExit(f"link.py: error: {path} is no 32-bit object")
        self.strings = self.table + self.symbol_count * 18
        self.symbols, self.added = [], []
        i = 0
        while i < self.symbol_count:
            raw, value, section, type_, storage, aux = struct.unpack_from("<8sIhHBB", d, self.table + i * 18)
            if storage in (EXTERNAL, STATIC, WEAK):
                self.symbols.append(Symbol(self.text(raw), value, section, type_, storage, i))
            i += 1 + aux
        self.comdat = {n + 1 for n in range(self.count) if self.flags(n) & 0x1000}

    def text(self, raw):
        if raw[:4] == b"\0\0\0\0":
            at = self.strings + struct.unpack_from("<I", raw, 4)[0]
            return self.data[at:self.data.index(b"\0", at)].decode()
        return raw.rstrip(b"\0").decode()

    def flags(self, n):
        return struct.unpack_from("<I", self.data, 20 + n * 40 + 36)[0]

    def size(self, n):
        return struct.unpack_from("<I", self.data, 20 + n * 40 + 16)[0]

    def write(self, path, section):
        """section: the name for where the variables go, or None to leave them"""
        d = self.data
        head, table, strings = d[:self.table], d[self.table:self.strings], d[self.strings:]
        if section:
            for n in range(self.count):
                at = 20 + n * 40
                flags = self.flags(n)
                if flags & 0x20 or not flags & 0x80000000 or d[at:at + 4] == b".CRT":
                    continue
                head[at:at + 8] = section.encode().ljust(8, b"\0")
                if flags & 0x80:  # starts as zeros: here it has them, to be in one piece with the others
                    struct.pack_into("<I", head, at + 20, len(head))
                    head += bytes(self.size(n))
                    struct.pack_into("<I", head, at + 36, flags & ~0x80 | 0x40)
        def put(name):
            at = len(strings)
            strings.extend(name.encode() + b"\0")
            return struct.pack("<II", 0, at)
        for s in self.symbols:
            if s.new is not None:
                table[s.index * 18:s.index * 18 + 8] = put(s.new)
        for name, section_, value, type_ in self.added:
            table += put(name) + struct.pack("<IhHBB", value, section_, type_, EXTERNAL, 0)
        struct.pack_into("<I", strings, 0, len(strings))
        struct.pack_into("<II", head, 8, len(head), len(table) // 18)
        path.write_bytes(head + table + strings)


class Linker:
    def __init__(self, decomp, objects):
        self.objects = objects
        self.errors, self.notes = [], []
        self.asm, self.thunks, self.aliases, self.dispatch = [], {}, {}, {}
        # (target) -> name -> {parameters: address}
        self.old = collections.defaultdict(lambda: collections.defaultdict(dict))
        for line in Path(__file__).with_name("symbols.txt").read_text().splitlines():
            if line[0] != "#":
                target, address, name = line.split()
                self.know(target, name, int(address, 16))
        for name, address in re.findall(r"^([^\s/]+) = (0x\w+);", (decomp / "config/cxx_syms.txt").read_text(), re.M):
            self.know("other", name, int(address, 16))
        for name, address in re.findall(r"^([^\s/]+) = (0x\w+);", (decomp / "config/symbol_addrs.main.txt").read_text(), re.M):
            self.know("library", name, int(address, 16))
        self.by_name = collections.defaultdict(dict)     # target -> symbol -> (object, symbol)
        self.by_address = collections.defaultdict(dict)  # target -> address -> (object, symbol)
        self.library = {}                                # address -> name in psx.dll or the C library
        for name, args in self.old["library"].items():
            for address in args.values():
                if not ADDRESS.search(name) and "::" not in name:
                    self.library[address] = name
        self.collect()

    def know(self, target, name, address):
        n, args = old_name(name)
        self.old[target][n].setdefault(args, address)

    def find(self, target, name):
        """the PS1's address of a symbol that a source of target names"""
        n, args, _, _ = new_name(name)
        for where in (target, "other", "library") if target == "main" else (target, *self.under(target), "other", "main", "library"):
            known = self.old[where].get(n)
            if known:
                if args in known:
                    return known[args]
                same = {a for k, a in known.items() if k is None or args is None or len(k) == len(args)}
                if len(same) == 1:
                    return same.pop()
                if len(set(known.values())) == 1:
                    return next(iter(known.values()))
        m = ADDRESS.search(n)
        return int(m[1], 16) if m else None

    @staticmethod
    def under(target):
        """the overlay that is in memory below this one"""
        return ("gl_20",) if target != "main" and int(target[3:]) >= 21 else ()

    def collect(self):
        for number, o in enumerate(self.objects):
            o.number = number
            for s in o.symbols:
                if s.storage == EXTERNAL and s.defined:
                    names = self.by_name[o.target]
                    shared = s.section in o.comdat
                    s.new = f"{o.target}|{s.name}" + (f"|{number}" if shared or s.name in names else "")
                    if s.name in ("_game_main", "_func_8002E60C", "_func_800B1E7C", "_nd_screen_changed"): # main.cpp and wide.c call them
                        s.new = None
                    old = names.get(s.name)
                    if old is None or (old[1].section in old[0].comdat and not shared):
                        names[s.name] = (o, s)
                elif s.storage == WEAK:
                    s.new = f"{o.target}|{s.name}|{number}"
        for target, names in self.by_name.items():
            for name, place in names.items():
                address = self.find(target, name)
                if address is None:
                    continue
                known = self.by_address[target].get(address)
                if known is None or (known[1].section in known[0].comdat and place[1].section not in place[0].comdat):
                    self.by_address[target][address] = place
        # A method of an overlay's class that overrides the main program's has the name of that one, and if symbols.txt
        # does not have it (an inline one), its address too: it is not what others call there.
        for target in OVERLAYS:
            for address, place in list(self.by_address[target].items()):
                theirs = self.by_address["main"].get(address)
                if theirs and theirs[1].name != place[1].name:
                    del self.by_address[target][address]
        self.sorted = {t: sorted(a) for t, a in self.by_address.items()}

    # ---- between two ways to call ---------------------------------------------

    def alias(self, place):
        """a name for a symbol that assembly can write"""
        o, s = place
        key = (o.number, s.index)
        if key not in self.aliases:
            self.aliases[key] = f"nd_f{len(self.aliases)}"
            if s.section == 0:
                raise SystemExit(f"link.py: error: {s.name} is common")
            o.added.append(("_" + self.aliases[key], s.section, s.value, s.type))
        return self.aliases[key]

    def words(self, t, name):
        if t.endswith("*") or t.endswith("&") or t in NARROW or t in ("int", "unsigned int", "long", "unsigned long", "float"):
            return 1
        if t.endswith(")") or "(" in t:
            return 1
        base = t.replace(" const", "")
        if base in NARROW or base in ("int", "unsigned int", "long", "unsigned long"):
            return 1
        if base in SIZES:
            return SIZES[base]
        self.errors.append(f"how large is {t}, a parameter of {name}?")
        return 1

    def bind(self, name, place):
        """What an undefined symbol called `name` becomes for `place` to be what it means"""
        o, s = place
        final = s.new or s.name
        caller, callee = new_name(name), new_name(s.name)
        cthis, dthis = caller[2] == "thiscall", callee[2] == "thiscall"
        if (caller[2] is None and name[0] == "?") or not (s.type & 0x20 or s.section and o.flags(s.section - 1) & 0x20):
            return final  # a variable
        known = caller[2] is not None and callee[2] is not None and "..." not in caller[1] and "..." not in callee[1]
        widen, result = [], None
        if known:
            if len(caller[1]) == len(callee[1]):
                widen = [NARROW.get(a) if b not in NARROW else None for a, b in zip(caller[1], callee[1])]
            if callee[3] in NARROW and caller[3] not in NARROW and caller[3] != "void":
                result = NARROW[callee[3]], "ax" if "short" in callee[3] else "al"
        if cthis == dthis and not any(widen) and not result:
            return final
        key = (final, caller[2] and tuple(caller[1]), cthis, bool(result))
        if key in self.thunks:
            return "_" + self.thunks[key]
        label = self.thunks[key] = f"nd_t{len(self.thunks)}"
        for t in (caller[3], callee[3]):
            if t and t.split(" const")[0] in SIZES:
                self.errors.append(f"{name} and {s.name} give back a structure")
        params = caller[1] if cthis or not dthis else callee[1]
        params = [] if params is None else list(params)
        if cthis and callee[1] is None and callee[0].startswith("~"):
            self.errors.append(f"{name}: a destructor as a C function")
        if "..." in params:
            self.errors.append(f"{name}: any number of parameters")
        sizes = [self.words(t, name) for t in params]
        total, code = sum(sizes), []
        if not cthis and dthis:  # the object is the first one on the stack
            first = 1
        else:
            first = 0
        flat = []
        for k, size in enumerate(sizes):
            flat += [(widen[k] if k < len(widen) else None, params[k])] * size
        for k in reversed(range(total)):
            at = 4 * (first + 1 + k) + 4 * (total - 1 - k)
            move, t = flat[k]
            if move:
                code += [f"    {move} eax, {'WORD' if 'short' in t else 'BYTE'} PTR [esp+{at}]", "    push eax"]
            else:
                code.append(f"    push DWORD PTR [esp+{at}]")
        if dthis and not cthis:
            code.append(f"    mov ecx, [esp+{4 * total + 4}]")
        if cthis and not dthis:
            code.append("    push ecx")
        code.append(f"    call {self.alias(place)}")
        if not dthis and (total or cthis):
            code.append(f"    add esp, {4 * (total + (1 if cthis else 0))}")
        if result:
            code.append(f"    {result[0]} eax, {result[1]}")
        code.append(f"    ret {4 * total}" if cthis and total else "    ret")
        self.asm += [f"; {name}", f"; -> {s.name}", f"PUBLIC {label}", f"{label} PROC", *code, f"{label} ENDP"]
        return "_" + label

    # ---- what each symbol is ----------------------------------------------------

    @staticmethod
    def is_code(place):
        o, s = place
        return bool(s.section > 0 and o.flags(s.section - 1) & 0x20)

    @staticmethod
    def add(o, name, section, value):
        if all(a[0] != name for a in o.added):
            o.added.append((name, section, value, 0))

    def inside(self, target, address, like=None):
        """a place inside a variable (of the type `like`): a new name for it"""
        known = self.sorted.get(target, [])
        import bisect
        i = bisect.bisect_right(known, address) - 1
        if i < 0:
            return None
        o, s = self.by_address[target][known[i]]
        if s.section == 0 or self.is_code((o, s)) or like and kind(s.name) != like:
            return None
        ends = [x.value for x in o.symbols if x.section == s.section and x.value > s.value and x.storage in (EXTERNAL, STATIC)]
        room = min(ends, default=o.size(s.section - 1)) - s.value
        apart = address - known[i]
        if apart >= room:
            return None
        name = f"{target}|{address:08X}"
        self.add(o, name, s.section, s.value + apart)
        return name

    def resolve(self, target, symbol):
        name = symbol.name
        own = self.by_name[target]
        if name in own:
            return self.bind(name, own[name])
        if name[0] == "_" and name[1:] in self.library.values():
            return "_" + self.rename(name[1:]) # and not an overload of the headers, which calls it
        address = self.find(target, name)
        if address is None:
            if name in self.by_name["main"]:
                return self.bind(name, self.by_name["main"][name])
            return None  # psx.dll's, or the C library's
        for where in (target, *self.under(target), "main"):
            place = self.by_address[where].get(address)
            if place:
                return self.bind(name, place)
        if address in self.library:
            return "_" + self.rename(self.library[address])
        for where in (target, *self.under(target), "main"):
            place = self.inside(where, address)
            if place:
                return place
        if address in PLACES:
            overlay, object_, text = PLACES[address]
            for o in self.objects:
                if o.target == overlay and o.path.name.startswith(object_):
                    for s in o.symbols:
                        if text in s.name and s.section > 0:
                            self.add(o, f"{overlay}|{address:08X}", s.section, s.value)
                            return f"{overlay}|{address:08X}"
        # of an overlay that may be loaded: the ones with that kind of thing there
        among = [v for v in OVERLAYS if target == "main" or target in ("gl_00", "gl_01", "gl_02", "gl_03") or v not in self.under(target)]
        code = bool(symbol.type & 0x20)
        if code and target == "gl_20":
            among = OVERLAYS[21:]
        others = [v for v in among if address in self.by_address[v] and self.is_code(self.by_address[v][address]) == code]
        if not code and name[0] == "?":
            others = [v for v in others if kind(self.by_address[v][address][1].name) in (kind(name), None)]
        elif not code:
            others = [v for v in others if name == self.by_address[v][address][1].name] or others
        if (target, address) in CHOICES:
            others = [CHOICES[target, address]]
        if not others:
            for v in among:
                place = None if code else self.inside(v, address, kind(name))
                if place:
                    return place
            return None  # nd_glue.cpp has it, or the linker complains
        if not code and len(others) > 1:
            self.errors.append(f"{target}: the variable {name} is in {' '.join(others)}")
        if len(others) == 1 or not code:
            return self.bind(name, self.by_address[others[0]][address])
        if name not in self.dispatch:
            k = len(self.dispatch)
            self.dispatch[name] = k, {v: self.bind(name, self.by_address[v][address]) for v in others}
        return f"_nd_x{self.dispatch[name][0]}"

    @staticmethod
    def rename(name):
        return "psx_" + name if name in OWN else name

    def run(self):
        for o in self.objects:
            for s in o.symbols:
                if s.storage == EXTERNAL and not s.defined:
                    s.new = self.resolve(o.target, s)

    def write_asm(self, path):
        text = ["; Generated by port/tools/link.py: do not edit.", ".686", ".model flat, C", "", "EXTERN nd_no_overlay:PROC"]
        for place in self.aliases.values():
            text.append(f"EXTERN {place}:PROC")
        tables, code = [], []
        for name, (k, functions) in self.dispatch.items():
            code += [f"; {name}: {' '.join(functions)}", f"PUBLIC nd_x{k}", f"nd_x{k} PROC", f"    jmp DWORD PTR nd_calls[{k * 4}]",
                     f"nd_x{k} ENDP"]
        lists = {v: [] for v in OVERLAYS}
        finals = {}
        for o in self.objects:
            for s in o.symbols:
                if s.new and s.defined:
                    finals[s.new] = (o, s)
        for name, (k, functions) in self.dispatch.items():
            for v, final in functions.items():
                label = final[1:] if final.startswith("_nd_t") else self.alias(finals[final])
                if f"EXTERN {label}:PROC" not in text and not label.startswith("nd_t"):
                    text.append(f"EXTERN {label}:PROC")
                lists[v] += [str(k), f"OFFSET {label}"]
        text += ["", ".code", *self.asm, *code, "", ".data", "PUBLIC nd_calls, nd_overlay_calls, nd_overlay_data",
                 "nd_calls LABEL DWORD", f"    DD {max(1, len(self.dispatch))} DUP (OFFSET nd_no_overlay)"]
        for v in OVERLAYS:
            text += [f"{v}_calls LABEL DWORD"] + [f"    DD {a}, {b}" for a, b in zip(lists[v][::2], lists[v][1::2])] + ["    DD -1"]
        text += ["nd_overlay_calls LABEL DWORD"] + [f"    DD OFFSET {v}_calls" for v in OVERLAYS]
        text += ["nd_overlay_data LABEL DWORD"] + [f"    DD OFFSET {v}_begin, OFFSET {v}_end" for v in OVERLAYS]
        for v in OVERLAYS:
            for letter, label in (("a", "begin"), ("z", "end")):
                text += [f'{v}{letter} SEGMENT DWORD READ WRITE ALIAS(".o{v[3:]}${letter}") \'DATA\'', f"{v}_{label} DD 0", f"{v}{letter} ENDS"]
        for letter, label in (("a", "begin"), ("z", "end")):
            text += [f'main{letter} SEGMENT DWORD READ WRITE ALIAS(".omn${letter}") \'DATA\'', f"PUBLIC nd_main_{label}", f"nd_main_{label} DD 0", f"main{letter} ENDS"]
        path.write_text("\n".join(text + ["END", ""]), newline="\n")


def main():
    decomp, listing, out = Path(sys.argv[1]), Path(sys.argv[2]), Path(sys.argv[3])
    objects = []
    for line in listing.read_text(encoding="utf-8-sig").splitlines():
        if line.strip():
            # .../game_gl_05.dir/Debug/area.obj
            objects.append(Object(Path(line.strip()), re.search(r"game_(main|gl_\d\d)\.dir", line)[1]))
    linker = Linker(decomp, objects)
    linker.run()
    out.mkdir(parents=True, exist_ok=True)
    linker.write_asm(out / "calls.asm")
    for error in sorted(set(linker.errors)):
        print(f"link.py: error: {error}")
    if linker.errors:
        return 1
    paths = []
    for o in objects:
        path = out / f"{o.target}_{o.path.name}"
        o.write(path, ".omn$m" if o.target == "main" else f".o{o.target[3:]}$m")
        paths.append(f'"{path}"')
    (out / "linked.rsp").write_text("\n".join(paths) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
