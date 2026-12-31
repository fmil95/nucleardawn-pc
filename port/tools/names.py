"""C++ names of both compilers, as text that can be compared: Class::Method, and its parameters."""
import ctypes
import functools
import re

BASIC = {"v": "void", "c": "char", "s": "short", "i": "int", "l": "long", "f": "float", "d": "double", "b": "bool",
         "x": "__int64", "w": "wchar_t", "e": "..."}


class Bad(Exception):
    pass


class Old:
    """Reads the names of g++ 2.8"""

    def __init__(self, text):
        self.s, self.i, self.types = text, 0, []

    def peek(self):
        return self.s[self.i] if self.i < len(self.s) else ""

    def number(self):
        m = re.compile(r"\d+").match(self.s, self.i)
        if not m:
            raise Bad
        self.i = m.end()
        return int(m[0])

    def name(self):
        if self.peek() == "t":
            self.i += 1
            base, count, args = self.name(), int(self.s[self.i]), []
            self.i += 1
            for _ in range(count):
                if self.peek() != "Z":
                    raise Bad
                self.i += 1
                args.append(self.type())
            return f"{base}<{','.join(args)}>"
        if self.peek() == "Q":
            count = int(self.s[self.i + 1])
            self.i += 2
            return "::".join(self.name() for _ in range(count))
        n = self.number()
        self.i += n
        if self.i > len(self.s) or not n:
            raise Bad
        return self.s[self.i - n:self.i]

    def type(self):
        c = self.peek()
        self.i += 1
        if c in "PR":
            return self.type() + (" *" if c == "P" else " &")
        if c == "C":
            t = self.type()
            return t + " const"
        if c == "G":
            return self.name()
        if c == "U":
            return "unsigned " + self.type()
        if c == "S":
            return "signed " + self.type()
        if c == "A":
            n = self.number()
            self.i += 1
            return self.type() + f" [{n + 1}]"
        if c == "F":
            args = []
            while self.peek() != "_":
                args.append(self.type())
            self.i += 1
            return self.type() + " (" + ",".join(args) + ")"
        if c == "T":
            return self.types[self.number()]
        if c.isdigit() or c in "tQ":
            self.i -= 1
            return self.name()
        if c in BASIC:
            return BASIC[c]
        raise Bad

    def args(self):
        while self.i < len(self.s):
            if self.peek() == "N":
                count, which = int(self.s[self.i + 1]), int(self.s[self.i + 2])
                self.i += 3
                self.types += [self.types[which]] * count
            else:
                self.types.append(self.type())
        return self.types


@functools.lru_cache(None)
def old_name(n):
    """(name, parameters or None) of a symbol of the PS1 build"""
    if m := re.fullmatch(r"_\._(.*)", n):
        try:
            cls = Old(m[1]).name()
            return f"{cls}::~{cls.split('<')[0]}", ()
        except Bad:
            return n, None
    n2 = n.replace("__dl__", "operator delete__", 1) if n.startswith("__dl__") else n
    n2 = n2.replace("__nw__", "operator new__", 1) if n.startswith("__nw__") else n2
    for m in re.finditer("__", n2):
        rest = n2[m.end():]
        if not rest or not (rest[0].isdigit() or rest[0] in "FCtQ"):
            continue
        try:
            o = Old(rest)
            if rest[0] == "F":
                o.i = 1
                return n2[:m.start()], tuple(o.args())
            if rest[0] == "C":
                o.i = 1
            cls = o.name()
            o.types = [cls]
            args = tuple(o.args()[1:])
            return f"{cls}::{n2[:m.start()] or cls.split('<')[0]}", args
        except (Bad, IndexError, ValueError):
            pass
    return n, None


undecorate = ctypes.windll.dbghelp.UnDecorateSymbolName
CALL = re.compile(r"(?:(?:public|protected|private): )?(static |virtual )?(?:(.*?) ?)?(__thiscall|__cdecl) (.*?)\((.*)\)(?: ?const)?$")


def tidy(t):
    t = re.sub(r"\b(class|struct|enum|union) ", "", t)
    return re.sub(r"(?<=\*) ?const$", "", t).strip()


def split(args):
    out, depth, start = [], 0, 0
    for i, c in enumerate(args):
        depth += (c in "(<[") - (c in ")>]")
        if c == "," and depth == 0:
            out.append(args[start:i])
            start = i + 1
    return [tidy(a) for a in out + [args[start:]]]


@functools.lru_cache(None)
def new_name(n):
    """(name, parameters or None, 'thiscall' / 'cdecl' / None, result) of a symbol of the PC build"""
    if not n.startswith("?"):
        return n[1:] if n.startswith("_") else n, None, None, None
    b = ctypes.create_string_buffer(8192)
    undecorate(n.encode(), b, 8192, 0)
    text = b.value.decode()
    m = CALL.match(text)
    if m and "`" not in m[4]:
        args = split(m[5])
        return tidy(m[4]), tuple(a for a in args if a != "void"), m[3][2:], tidy(m[2] or "")
    m = re.search(r"((?:\w+(?:<.*>)?::)*\w+)(?:\[.*)?$", text)
    return (m[1] if m else text), None, None, None
