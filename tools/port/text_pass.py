#!/usr/bin/env python3
"""Moves the visible text of the ported game files into the text tables.

  text_pass.py [--game x1|x2|x3] report        classifies every string literal and prints the summary
  text_pass.py [--game x1|x2|x3] apply         rewrites the files and writes the text tables and identifiers
  text_pass.py [--game x1|x2|x3] list [class]  prints every literal with its place, class and reason

The pass works on one game (x1 unless --game says another; the examples below are Episode I's,
and the other games have the same names with their own prefix). It reads the files under
games/x1/src and the headers they include.
Every string literal is put in one of three classes by where it goes (the function that
receives it, the table or object that holds it), with the rules and per-string overrides of
x1_text_rules.txt beside this script:

  text    visible text of the game. It moves into games/x1/text/<unit>.en.txt under a stable
          identifier, and the code reads it with x1_text(X1_TEXT_<UNIT>_<KEY>)
  debug   a diagnostic of the original or of the port, which goes to the log. It stays in the
          code after a check that it carries none of the names of tools/ci/legal_scan.py
  ident   a file path, a resource, class or method name, a format directive or any other
          string that the code compares or looks up. It stays in the code

A literal that no rule decides is undecided, and apply refuses to run while one is left.

How the code changes:
  - A literal in code becomes x1_text(id).
  - A constant file scope array that holds one string (const char name[] = "...") goes, with
    its declarations, and every use of the name becomes x1_text(id), or X1_TEXT_CELL(id) in
    a table. A comment whose paragraph goes entirely goes with it.
  - An array that the code writes into or takes the size of keeps its size and gets a copy of
    the string (X1_TEXT_ARRAY). A pointer object (const char *name = "...") stays and the
    mount sets it (X1_TEXT_CELL).
  - A cell of a static table cannot call a function. It holds X1_TEXT_CELL(id) (a null
    pointer) or X1_TEXT_ARRAY(id) (zeros), the table loses its const, and a list at the end of
    the file names each cell and its identifier (X1_TEXT_CELLS). x1_text_mount fills the cells
    before the game starts, and an overlay load fills its own again (x1_text.h).
  - The lines it changed are formatted with clang-format when it is installed.

Identifiers: a named object keeps its name (x1_ethNameSpeedBoostText becomes
eth_name_speed_boost_text, a static one gets the file's name in front), a table cell is named
after its table and the words of its text, any other literal after its file and the words of
its text. They do not depend on line numbers. games/x1/include/x1_text_ids.h is made from the
tables: an enumerator per entry and the FNV-1a hash of "<unit>.<key>" by which the program
finds the entry in a table.

The pass is rerunnable. On a tree where it ran before, the moved literals are gone, the markers
and lists it wrote are read back and the tables keep their entries and their order. New text
gets new entries. Running it twice in a row changes nothing.
"""
import collections
import fnmatch
import os
import re
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
LANGUAGE = "en"
CLASSES = ("text", "debug", "ident")
# What differs between the games: the units of the program and the name the tables carry.
GAMES = {
    "x1": {"units": ("main", "ov01", "ov02", "ov10", "ov11", "ov12", "ssd"), "title": "Episode I"},
    "x2": {"units": ("main", "ov01", "ov02"), "title": "Episode II"},
    "x3": {"units": ("main", "ov01", "ov02", "ov04"), "title": "Episode III"},
}


def configure(game):
    """Points the pass at one game. G is the prefix of its names and GU the same in capitals."""
    global G, GU, TITLE, ROOT, RULES, TEXT_DIR, IDS_HEADER, UNITS, BIND_BEGIN, OWN, FROZEN, ENUM_NAME, MARKERS
    G, GU = game, game.upper()
    TITLE = GAMES[game]["title"]
    ROOT = os.path.join(REPO, "games", game)
    RULES = os.path.join(os.path.dirname(os.path.abspath(__file__)), f"{game}_text_rules.txt")
    TEXT_DIR = os.path.join(ROOT, "text")
    IDS_HEADER = os.path.join(ROOT, "include", f"{game}_text_ids.h")
    UNITS = GAMES[game]["units"]
    BIND_BEGIN = f"/* TEXT: cells of the tables of this file that {game}_text_mount fills. */"
    # The accessor's header and the identifiers: the pass's own files, not game text.
    OWN = {f"include/{game}_text.h", f"include/{game}_text_ids.h"}
    # Files the pass never changes: shared declarations and the vector library, which other work owns.
    FROZEN = {"include/shared.h", "include/vu0_macro.h", "include/quadword.h", f"include/{game}_vecmath.h"}
    ENUM_NAME = re.compile(GU + "_TEXT_(" + "|".join(u.upper() for u in UNITS) + r")_([A-Z0-9_]+)$")
    MARKERS = (GU + "_TEXT_CELL", GU + "_TEXT_ARRAY")



sys.path.insert(0, os.path.join(REPO, "tools", "ci"))
import legal_scan  # noqa: E402

KEYWORDS = {
    "if", "while", "for", "switch", "return", "sizeof", "case", "do", "else", "goto", "break", "continue",
    "default", "typedef", "struct", "union", "enum", "static", "extern", "const", "volatile", "inline",
    "__attribute__", "_Static_assert", "_Alignof", "__typeof__", "typeof", "__builtin_offsetof", "_Generic",
}

TOKEN = re.compile(
    r"""
      (?P<ws>[ \t\r\n]+|\\\n)
    | (?P<comment>//[^\n]*|/\*.*?\*/)
    | (?P<pp>(?<![^\n])[ \t]*\#(?:[^\n\\/]|\\.|/(?![/*])|/\*.*?\*/|//[^\n]*)*)
    | (?P<string>(?:u8|[uUL])?"(?:\\.|[^"\\\n])*")
    | (?P<char>(?:[uUL])?'(?:\\.|[^'\\\n])*')
    | (?P<ident>[A-Za-z_]\w*)
    | (?P<number>\.?[0-9](?:[eEpP][+-]|[\w.])*)
    | (?P<punct>->|\+\+|--|<<=|>>=|<<|>>|<=|>=|==|!=|&&|\|\||[-+*/%&|^!]=|\.\.\.|\#\#|[^\s])
    """,
    re.S | re.X,
)


class Tok:
    __slots__ = ("kind", "text", "start", "end")

    def __init__(self, kind, text, start, end):
        self.kind, self.text, self.start, self.end = kind, text, start, end

    def __repr__(self):
        return f"{self.kind}:{self.text!r}"


def tokenize(text, keep_pp=True):
    out = []
    pos = 0
    while pos < len(text):
        m = TOKEN.match(text, pos)
        if not m:
            raise ValueError(f"cannot tokenize at offset {pos}: {text[pos:pos + 40]!r}")
        kind = m.lastgroup
        if kind not in ("ws", "comment"):
            out.append(Tok(kind, m.group(), m.start(), m.end()))
        pos = m.end()
    return out


# ---------------------------------------------------------------------------------------
# C string literals


def decode_literal(token_text):
    """The bytes of one C string literal token (without the terminating zero)."""
    body = token_text[token_text.index('"') + 1:-1]
    out = bytearray()
    i = 0
    raw = body.encode("utf-8", errors="surrogateescape")
    while i < len(raw):
        c = raw[i]
        if c != 0x5C:
            out.append(c)
            i += 1
            continue
        n = raw[i + 1]
        i += 2
        simple = {ord("n"): 10, ord("t"): 9, ord("r"): 13, ord("0"): 0, ord("a"): 7, ord("b"): 8,
                  ord("f"): 12, ord("v"): 11, ord("e"): 27, ord("\\"): 92, ord('"'): 34, ord("'"): 39, ord("?"): 63}
        if n == ord("x"):
            j = i
            while j < len(raw) and chr(raw[j]) in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(raw[i:j], 16) & 0xFF)
            i = j
        elif ord("0") <= n <= ord("7"):
            j = i - 1
            while j < len(raw) and j < i + 2 and ord("0") <= raw[j] <= ord("7"):
                j += 1
            out.append(int(raw[i - 1:j], 8) & 0xFF)
            i = j
        elif n in simple:
            out.append(simple[n])
        else:
            raise ValueError(f"unknown escape in {token_text!r}")
    return bytes(out)


def encode_literal(data):
    """One C string literal for the bytes, in the table's spelling: printable ASCII as it is,
    the usual escapes, every other byte as three octal digits (which a following digit cannot
    extend, unlike a hexadecimal escape)."""
    out = ['"']
    for b in data:
        if b == 0x22:
            out.append('\\"')
        elif b == 0x5C:
            out.append("\\\\")
        elif b == 10:
            out.append("\\n")
        elif b == 9:
            out.append("\\t")
        elif 0x20 <= b < 0x7F:
            out.append(chr(b))
        else:
            out.append(f"\\{b:03o}")
    out.append('"')
    return "".join(out)


CONVERSION = re.compile(rb"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|j|z|t|L)?([diouxXeEfFgGaAcspn%])")


def conversions(data):
    """The conversion letters of a format string in order, without the escaped percent signs."""
    return "".join(m.group(1).decode() for m in CONVERSION.finditer(data) if m.group(1) != b"%")


# ---------------------------------------------------------------------------------------
# Files


def ported_files():
    names = []
    src_root = os.path.join(ROOT, "src")
    for folder, _, files in os.walk(src_root):
        for name in files:
            if name.endswith((".c", ".h")):
                names.append(os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/"))
    return sorted(names)


def included_headers(files):
    """The headers that the files include, directly or through other headers, that are not in
    the list themselves. The pass reads them as part of the files that include them."""
    known = set(files)
    extra = set()
    todo = list(files)
    while todo:
        rel = todo.pop()
        for m in re.finditer(r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', read(os.path.join(ROOT, rel)), re.M):
            found = resolve_include(rel, m.group(1))
            if found and found not in known and found not in extra and found not in OWN:
                extra.add(found)
                todo.append(found)
    return sorted(extra)


def resolve_include(rel, name):
    parts = rel.split("/")
    candidates = [os.path.join(os.path.dirname(rel), name), os.path.join("include", name), os.path.join("src/main", name)]
    if parts[0] == "src":
        candidates.append(os.path.join("/".join(parts[:3] if parts[1] == "audio" else parts[:2]), name))
    for c in candidates:
        c = os.path.normpath(c).replace(os.sep, "/")
        if os.path.exists(os.path.join(ROOT, c)):
            return c
    return None


configure("x1")


def unit_of(rel):
    parts = rel.split("/")
    if parts[0] == "src":
        return "ssd" if parts[1] == "audio" else parts[1]
    if len(parts) > 2 and parts[1] in UNITS:
        return parts[1]
    if len(parts) > 2 and parts[1] in ("ssd", "rssd"):
        return "ssd"
    return "main"


def read(path):
    with open(path, encoding="utf-8", errors="surrogateescape", newline="") as handle:
        return handle.read()


def write(path, text):
    with open(path, "w", encoding="utf-8", errors="surrogateescape", newline="") as handle:
        handle.write(text)


def snake(name):
    name = re.sub(r"^" + G + "_", "", name)
    name = re.sub(r"([a-z0-9])([A-Z])", r"\1_\2", name)
    name = re.sub(r"([A-Z]+)([A-Z][a-z])", r"\1_\2", name)
    return re.sub(r"_+", "_", name).strip("_").lower()


# ---------------------------------------------------------------------------------------
# Where a literal goes


class Literal:
    """One string literal (adjacent pieces joined) and its place in the code."""

    def __init__(self, rel, toks, first, last):
        self.rel = rel
        self.first, self.last = first, last  # token indexes
        self.start, self.end = toks[first].start, toks[last].end
        self.pieces = [t for t in toks[first:last + 1]]
        macros = STRING_MACROS
        self.mixed = any(t.kind != "string" and t.text not in macros for t in self.pieces)
        self.data = b"".join(decode_literal(t.text) if t.kind == "string" else macros.get(t.text, (b"",))[0]
                             for t in self.pieces)
        self.function = None   # enclosing function
        self.call = None       # innermost call: callee name
        self.arg = None        # its argument index
        self.calls = ()        # all enclosing calls, innermost first
        self.decl = None       # declaration whose initializer holds the literal
        self.path = None       # brace path inside that initializer
        self.head = None       # tokens of the declaration before its name
        self.macro = None      # name of the macro whose body holds the literal
        self.where = None      # other places: return, assign, case, sizeof, attribute, condition
        self.name = None       # for the use of a named string object: its name
        self.marker = None     # for a cell marker of an earlier run: its identifier
        self.decl_open = None  # token index of the initializer's outer brace
        self.decl_start = None  # token index of the declaration's first token
        self.line = 0
        self.cls = None
        self.reason = None
        self.key = None

    def label(self):
        if self.macro:
            return f"macro {self.macro}"
        if self.decl:
            return f"init {self.decl}{''.join(f'[{p}]' for p in self.path or [])}"
        if self.call:
            return f"call {self.call}:{self.arg}"
        return self.where or "expr"


def statement_start(toks, i):
    """Index of the first token of the statement or declaration that holds token i."""
    depth = 0
    j = i - 1
    while j >= 0:
        t = toks[j].text
        if t in ")]":
            depth += 1
        elif t in "([":
            if depth == 0:
                return j + 1
            depth -= 1
        elif depth == 0 and t in ";{}" and toks[j].kind == "punct":
            return j + 1
        elif toks[j].kind == "pp":
            return j + 1
        j -= 1
    return 0


def analyse_file(rel, text, names=frozenset()):
    """The literals of a file with their places, the uses of the given object names, and the
    file's tokens."""
    toks = tokenize(text)
    lits = []
    refs = []
    # A stack of open brackets: (char, info). For "(" info is (callee, arg index) or None.
    # For "{" info is ("body", function) / ("init", decl, head, path list) / ("block", None).
    stack = []
    function = None
    line_of = LineIndex(text)
    i = 0
    n = len(toks)
    while i < n:
        t = toks[i]
        if t.kind == "pp":
            m = re.match(r"\s*#\s*define\s+(\w+)", t.text)
            if m and '"' in t.text:
                for sub in tokenize_pp_body(t, m.end()):
                    lit = Literal(rel, sub, 0, len(sub) - 1)
                    lit.macro = m.group(1)
                    lit.line = line_of(lit.start)
                    lits.append(lit)
            i += 1
            continue
        if t.kind == "string" or (is_piece(t) and i + 1 < n and (toks[i + 1].kind == "string" or is_piece(toks[i + 1]))
                                  and t.text in STRING_MACROS):
            j = i
            while j + 1 < n and (toks[j + 1].kind == "string" or is_piece(toks[j + 1])):
                j += 1
            while toks[j].kind != "string" and toks[j].text not in STRING_MACROS:
                j -= 1
            if j == i and t.kind != "string":
                i += 1
                continue
            lit = Literal(rel, toks, i, j)
            lit.line = line_of(lit.start)
            lit.function = function
            place(lit, toks, stack)
            lits.append(lit)
            i = j + 1
            continue
        if t.kind == "ident" and t.text in MARKERS and i + 3 < n and toks[i + 1].text == "(":
            ref = Literal(rel, toks, i, i + 3)
            ref.name = t.text
            ref.marker = toks[i + 2].text
            ref.line = line_of(t.start)
            ref.function = function
            place(ref, toks, stack)
            refs.append(ref)
            i += 4
            continue
        if t.kind == "ident" and t.text in names and not (i and toks[i - 1].text in (".", "->")):
            ref = Literal(rel, toks, i, i)
            ref.name = t.text
            ref.line = line_of(t.start)
            ref.function = function
            if is_declaration(toks, i):
                ref.where = "declaration"
            else:
                place(ref, toks, stack)
            refs.append(ref)
        if t.kind == "punct":
            c = t.text
            if c == "(":
                prev = toks[i - 1] if i else None
                callee = None
                if prev is not None and prev.kind == "ident" and prev.text not in KEYWORDS:
                    callee = prev.text
                elif prev is not None and prev.text == ")":
                    callee = indirect_callee(toks, i - 1)
                elif prev is not None and prev.kind == "ident" and prev.text in ("sizeof", "_Static_assert",
                                                                                 "__attribute__"):
                    callee = prev.text
                stack.append(["(", callee, 0])
            elif c == "[":
                stack.append(["[", None, 0])
            elif c == "{":
                info = brace_kind(toks, i, stack)
                if info[0] == "body" and not any(s[0] == "{" for s in stack):
                    function = info[1]
                stack.append(["{", info, 0])
            elif c in ")]}":
                if stack:
                    top = stack.pop()
                    if top[0] == "{" and top[1][0] == "body" and not any(s[0] == "{" for s in stack):
                        function = None
            elif c == "," and stack:
                stack[-1][2] += 1
            elif c == ";" and stack and stack[-1][0] == "{" and stack[-1][1][0] != "init":
                pass
        i += 1
    return toks, lits, refs


def is_declaration(toks, i):
    """True when the name at token i is declared or defined there (extern or not)."""
    start = statement_start(toks, i)
    head = toks[start:i]
    if not head or i + 1 >= len(toks) or toks[i + 1].text not in ("[", ";", "=", ","):
        return False
    return all(t.kind == "ident" or t.text == "*" for t in head) and any(
        t.text in ("char", "const", "extern", "static", "u8", "s8") for t in head)


# String macros of the ported files: name -> (bytes, spelling of the literal).
STRING_MACROS = {}


def is_piece(tok):
    """A token that joins adjacent string literals: a string macro or an inttypes.h macro."""
    return tok.kind == "ident" and (tok.text in STRING_MACROS or re.match(r"PRI[diouxX](8|16|32|64|PTR)$", tok.text))


def collect_string_macros(texts):
    for text in texts:
        for m in re.finditer(r'^[ \t]*#[ \t]*define[ \t]+(\w+)[ \t]+\(?((?:"(?:\\.|[^"\\\n])*"[ \t]*)+)\)?[ \t]*$', text, re.M):
            pieces = re.findall(r'"(?:\\.|[^"\\\n])*"', m.group(2))
            STRING_MACROS.setdefault(m.group(1), (b"".join(decode_literal(p) for p in pieces), " ".join(pieces)))


class LineIndex:
    def __init__(self, text):
        self.starts = [0] + [m.end() for m in re.finditer(r"\n", text)]

    def __call__(self, offset):
        import bisect
        return bisect.bisect_right(self.starts, offset)


def tokenize_pp_body(tok, offset):
    """Groups of adjacent string tokens inside a #define body, with offsets in the file."""
    body = tok.text[offset:]
    sub = tokenize(body)
    groups = []
    cur = []
    for s in sub:
        s.start += tok.start + offset
        s.end += tok.start + offset
        if s.kind == "string":
            cur.append(s)
        else:
            if cur:
                groups.append(cur)
            cur = []
    if cur:
        groups.append(cur)
    return groups


def indirect_callee(toks, close):
    """For X1_OVERLAY_CALL(n, f)(args) the callee is f."""
    depth = 0
    j = close
    while j >= 0:
        if toks[j].text == ")":
            depth += 1
        elif toks[j].text == "(":
            depth -= 1
            if depth == 0:
                break
        j -= 1
    if j > 0 and toks[j - 1].text == GU + "_OVERLAY_CALL":
        return toks[close - 1].text
    return None


def brace_kind(toks, i, stack):
    prev = toks[i - 1] if i else None
    if stack and stack[-1][0] == "{" and stack[-1][1][0] == "init":
        parent = stack[-1]
        designator = designator_before(toks, i)
        path = parent[1][3] + [designator if designator is not None else parent[2]]
        return ("init", parent[1][1], parent[1][2], path, parent[1][4], parent[1][5])
    if prev is not None and prev.text == "=":
        start = statement_start(toks, i - 1)
        name, head = declared_name(toks, start, i - 1)
        if name:
            return ("init", name, head, [], i, start)
        return ("init", None, None, [], i, start)
    if prev is not None and prev.text == ")" and not stack:
        # A function body: the name before the parameter list.
        depth = 0
        j = i - 1
        while j >= 0:
            if toks[j].text == ")":
                depth += 1
            elif toks[j].text == "(":
                depth -= 1
                if depth == 0:
                    break
            j -= 1
        name = toks[j - 1].text if j > 0 and toks[j - 1].kind == "ident" else None
        return ("body", name)
    if prev is not None and prev.kind == "ident" and not stack:
        # struct S {, enum E {
        return ("type", prev.text)
    return ("block", None)


def designator_before(toks, i):
    """The designator written before an initializer element at token i (.field = or [n] =)."""
    if i >= 3 and toks[i - 1].text == "=" and toks[i - 3].text == ".":
        return "." + toks[i - 2].text
    if i >= 4 and toks[i - 1].text == "=" and toks[i - 2].text == "]":
        j = i - 2
        while j > 0 and toks[j].text != "[":
            j -= 1
        return "[" + "".join(t.text for t in toks[j + 1:i - 2]) + "]"
    return None


def declared_name(toks, start, eq):
    """The declared name and the tokens before it for `<head> name [dims] = ...`, or None."""
    j = eq - 1
    while j >= start and toks[j].text == "]":
        depth = 0
        while j >= start:
            if toks[j].text == "]":
                depth += 1
            elif toks[j].text == "[":
                depth -= 1
                if depth == 0:
                    break
            j -= 1
        j -= 1
    # __attribute__((...)) or a section macro between the name and the brackets
    if j < start or toks[j].kind != "ident":
        return None, None
    head = toks[start:j]
    if not head or any(t.kind not in ("ident", "punct") or t.text not in ("*",) and t.kind == "punct"
                       and t.text not in ("(", ")", ",") for t in head):
        return None, None
    if not any(t.kind == "ident" for t in head):
        return None, None
    return toks[j].text, [t.text for t in head]


def place(lit, toks, stack):
    calls = [(s[1], s[2]) for s in reversed(stack) if s[0] == "("]
    lit.calls = tuple(c for c in calls)
    inner = None
    for s in reversed(stack):
        if s[0] == "(":
            if s[1] is not None:
                inner = s
                break
        elif s[0] == "{":
            break
    if inner is not None:
        lit.call, lit.arg = inner[1], inner[2]
        if inner[1] in ("sizeof", "_Static_assert", "__attribute__"):
            lit.where = inner[1]
            lit.call = None
        return
    for s in reversed(stack):
        if s[0] == "{":
            if s[1][0] == "init":
                designator = designator_before(toks, lit.first)
                lit.decl = s[1][1]
                lit.head = s[1][2]
                lit.path = s[1][3] + [designator if designator is not None else s[2]]
                lit.decl_open, lit.decl_start = s[1][4], s[1][5]
                return
            break
    # Not in a call and not in a braced initializer: look at the statement.
    start = statement_start(toks, lit.first)
    before = toks[lit.first - 1] if lit.first else None
    if before is not None and before.text == "=":
        name, head = declared_name(toks, start, lit.first - 1)
        if name:
            lit.decl, lit.head, lit.path = name, head, []
            lit.decl_open, lit.decl_start = None, start
            return
        lit.where = "assign " + " ".join(t.text for t in toks[start:lit.first - 1])[-60:]
        return
    first = toks[start].text if start < len(toks) else ""
    if first == "return":
        lit.where = "return"
    elif first == "case":
        lit.where = "case"
    elif any(s[0] == "(" for s in stack):
        lit.where = "paren"
    else:
        lit.where = "expr " + " ".join(t.text for t in toks[start:lit.first])[-60:]


# ---------------------------------------------------------------------------------------
# Rules


class Rules:
    """The reviewed rules of x1_text_rules.txt. Each line: a kind, a pattern, a class."""

    def __init__(self, path):
        self.call = []      # (function glob, arg or None, class)
        self.decl = []      # (file glob, name glob, class)
        self.object = []    # (file glob, name glob, class): named string objects
        self.macro = []     # (file glob, macro glob, class)
        self.where = []     # (where glob, class)
        self.content = []   # (sink function glob, regex, class): for sinks that take any string
        self.file = []      # (file glob, class): what no other rule decides in a file
        self.string = {}    # (file, function, text literal) -> class
        self.used = collections.Counter()
        self.lines = set()
        with open(path, encoding="utf-8") as handle:
            for number, line in enumerate(handle, 1):
                line = line.rstrip("\n")
                if not line.strip() or line.lstrip().startswith("#"):
                    continue
                self.lines.add(number)
                kind, _, rest = line.strip().partition(" ")
                rest = rest.strip()
                if kind == "string":
                    m = re.match(r'(\S+)\s+(\S+)\s+((?:"(?:\\.|[^"\\])*"\s*)+)\s+(\w+)$', rest)
                    if not m:
                        raise SystemExit(f"{path}:{number}: bad string rule")
                    data = b"".join(decode_literal(p) for p in re.findall(r'"(?:\\.|[^"\\])*"', m.group(3)))
                    self.string[(m.group(1), m.group(2), data)] = (m.group(4), number)
                    continue
                fields = rest.split()
                cls = fields[-1]
                if cls not in CLASSES:
                    raise SystemExit(f"{path}:{number}: unknown class {cls}")
                if kind == "call":
                    name, _, arg = fields[0].partition(":")
                    self.call.append((name, int(arg) if arg else None, cls, number))
                elif kind == "decl":
                    file_glob, _, name = fields[0].rpartition(":")
                    self.decl.append((file_glob or "*", name, cls, number))
                elif kind in ("object", "unused"):
                    file_glob, _, name = fields[0].rpartition(":")
                    self.object.append((file_glob or "*", name, cls, number, kind == "unused"))
                elif kind == "macro":
                    file_glob, _, name = fields[0].rpartition(":")
                    self.macro.append((file_glob or "*", name, cls, number))
                elif kind == "where":
                    self.where.append((" ".join(fields[:-1]), cls, number))
                elif kind == "file":
                    self.file.append((fields[0], cls, number))
                elif kind == "content":
                    m = re.match(r"(\S+)\s+/(.*)/\s+(\w+)$", rest)
                    if not m:
                        raise SystemExit(f"{path}:{number}: bad content rule")
                    self.content.append((m.group(1), re.compile(m.group(2).encode("latin-1"), re.S), m.group(3),
                                         number))
                else:
                    raise SystemExit(f"{path}:{number}: unknown rule kind {kind}")

    def classify_call(self, name, arg, data):
        for globs, regex, cls, number in self.content:
            if any(fnmatch.fnmatchcase(name, g) for g in globs.split("|")) and regex.search(data):
                self.used[number] += 1
                return cls, f"content of a {name} argument (rule line {number})"
        for glob, want, cls, number in self.call:
            if any(fnmatch.fnmatchcase(name, g) for g in glob.split("|")) and (want is None or want == arg):
                self.used[number] += 1
                return cls, f"call {glob} (rule line {number})"
        return None, None

    def classify_decl(self, rel, name):
        for file_glob, glob, cls, number in self.decl:
            if fnmatch.fnmatchcase(rel, file_glob) and any(fnmatch.fnmatchcase(name, g) for g in glob.split("|")):
                self.used[number] += 1
                return cls, f"table {glob} (rule line {number})"
        return None, None

    def classify_object(self, rel, name, used):
        for file_glob, glob, cls, number, unused_only in self.object:
            if unused_only and used:
                continue
            if fnmatch.fnmatchcase(rel, file_glob) and any(fnmatch.fnmatchcase(name, g) for g in glob.split("|")):
                self.used[number] += 1
                return cls, f"object {glob} (rule line {number})"
        return None, None

    def classify_macro(self, rel, name):
        for file_glob, glob, cls, number in self.macro:
            if fnmatch.fnmatchcase(rel, file_glob) and any(fnmatch.fnmatchcase(name, g) for g in glob.split("|")):
                self.used[number] += 1
                return cls, f"macro {glob} (rule line {number})"
        return None, None

    def classify_where(self, where):
        where = " ".join(where.split())
        for glob, cls, number in self.where:
            if fnmatch.fnmatchcase(where, glob):
                self.used[number] += 1
                return cls, f"place {glob} (rule line {number})"
        return None, None

    def classify_file(self, rel):
        for glob, cls, number in self.file:
            if any(fnmatch.fnmatchcase(rel, g) for g in glob.split("|")):
                self.used[number] += 1
                return cls, f"file {glob} (rule line {number})"
        return None, None

    def override(self, lit):
        if lit.data == b"" and not lit.mixed:
            return "ident", "an empty string is no text"
        scope = lit.function or lit.decl or lit.macro or "-"
        for key in ((lit.rel, scope, lit.data), (lit.rel, "*", lit.data)):
            if key in self.string:
                cls, number = self.string[key]
                self.used[number] += 1
                return cls, f"string override (rule line {number})"
        return None, None


# ---------------------------------------------------------------------------------------
# Types of tables, enough to name the cell that an initializer element fills


CHAR_TYPES = {"char", "u8", "s8", "uint8_t", "int8_t"}


class CType:
    """kind: scalar, pointer, char, array, struct."""

    def __init__(self, kind, elem=None, count=None, members=None, union=False):
        self.kind, self.elem, self.count, self.members, self.union = kind, elem, count, members, union

    def aggregate(self):
        return self.kind in ("array", "struct")

    def char_array(self):
        return self.kind == "array" and self.elem.kind == "char"


SCALAR = CType("scalar")
POINTER = CType("pointer")
CHAR = CType("char")


def match_bracket(toks, i):
    depth = 0
    for j in range(i, len(toks)):
        if toks[j].text in "({[" and toks[j].kind == "punct":
            depth += 1
        elif toks[j].text in ")}]" and toks[j].kind == "punct":
            depth -= 1
            if depth == 0:
                return j
    return len(toks) - 1


def split_top(toks, sep):
    out = []
    cur = []
    depth = 0
    for t in toks:
        if t.kind == "punct" and t.text in "({[":
            depth += 1
        elif t.kind == "punct" and t.text in ")}]":
            depth -= 1
        if t.text == sep and depth == 0 and t.kind == "punct":
            out.append(cur)
            cur = []
        else:
            cur.append(t)
    if cur:
        out.append(cur)
    return out


QUALIFIERS = ("const", "volatile", "static", "extern", "register", "inline", "restrict", "__restrict")


class Types:
    """Struct and typedef definitions of the ported files, and integer constants for array sizes."""

    def __init__(self, token_lists):
        self.structs = {}
        self.typedefs = {}
        self.constants = {}
        for toks in token_lists:
            self.collect(toks)

    def collect(self, toks):
        n = len(toks)
        i = 0
        while i < n:
            t = toks[i]
            if t.kind == "pp":
                m = re.match(r"\s*#\s*define\s+(\w+)\s+\(?\s*(0x[0-9A-Fa-f]+|\d+)[uUlL]*\s*\)?\s*(?:/[/*].*)?$",
                             t.text, re.S)
                if m:
                    self.constants.setdefault(m.group(1), int(m.group(2), 0))
            elif t.text == "typedef":
                end = statement_end(toks, i)
                self.typedef(toks[i + 1:end])
                i = end
            elif (t.text in ("struct", "union") and i + 2 < n and toks[i + 1].kind == "ident"
                  and toks[i + 2].text == "{"):
                close = match_bracket(toks, i + 2)
                self.structs.setdefault(toks[i + 1].text, (toks, i + 2, close, t.text == "union"))
                i = close
            elif t.text == "enum":
                k = i + 1
                while k < n and toks[k].text not in ("{", ";", ")", ","):
                    k += 1
                if k < n and toks[k].text == "{":
                    close = match_bracket(toks, k)
                    self.enum_constants(toks[k + 1:close])
                    i = close
            i += 1

    def enum_constants(self, body):
        value = 0
        for item in split_top(body, ","):
            if not item or item[0].kind != "ident":
                continue
            if len(item) > 2 and item[1].text == "=":
                v = self.evaluate(item[2:])
                if v is None:
                    continue
                value = v
            self.constants.setdefault(item[0].text, value)
            value += 1

    def typedef(self, body):
        k = 0
        while k < len(body) and body[k].text in QUALIFIERS:
            k += 1
        if k < len(body) and body[k].text in ("struct", "union", "enum"):
            j = k + 1
            if j < len(body) and body[j].kind == "ident":
                j += 1
            if j < len(body) and body[j].text == "{":
                j = match_bracket(body, j) + 1
            spec_end = j
        else:
            spec_end = spec_length(body)
        spec = body[:spec_end]
        for decl in split_top(body[spec_end:], ","):
            name, wraps = self.declarator(decl)
            if name:
                self.typedefs.setdefault(name, (spec, wraps))

    def declarator(self, toks):
        """The name of a declarator and the wrappers around the base type, innermost first:
        ('pointer',) or ('array', size tokens)."""
        for k, t in enumerate(toks):
            if t.text == ":":
                toks = toks[:k]
                break
        if not toks:
            return None, []
        if any(t.text == "(" for t in toks):
            name = next((t.text for t in toks if t.kind == "ident" and t.text not in KEYWORDS
                         and t.text not in QUALIFIERS), None)
            return name, [("pointer",)]
        wraps = []
        k = 0
        while k < len(toks) and (toks[k].text == "*" or toks[k].text in QUALIFIERS):
            if toks[k].text == "*":
                wraps.append(("pointer",))
            k += 1
        if k >= len(toks) or toks[k].kind != "ident":
            return None, []
        name = toks[k].text
        k += 1
        dims = []
        while k < len(toks) and toks[k].text == "[":
            close = match_bracket(toks, k)
            dims.append(toks[k + 1:close])
            k = close + 1
        # int *a[3][4] is an array of 3 arrays of 4 pointers: the last size is innermost.
        return name, wraps + [("array", d) for d in reversed(dims)]

    def evaluate(self, toks):
        if not toks:
            return None
        parts = []
        for t in toks:
            if t.kind == "ident":
                if t.text not in self.constants:
                    return None
                parts.append(str(self.constants[t.text]))
            elif t.kind == "number":
                parts.append(re.sub(r"[uUlL]+$", "", t.text))
            elif t.text in "+-*/()<<>>|&" or t.text in ("<<", ">>"):
                parts.append("//" if t.text == "/" else t.text)
            else:
                return None
        try:
            return int(eval(" ".join(parts), {"__builtins__": {}}))  # integer constant expressions only
        except Exception:
            return None

    def resolve_spec(self, spec, depth=0):
        """The type named by declaration specifiers, or None when it is not known."""
        if depth > 30:
            return None
        spec = [t for t in spec if t.text not in QUALIFIERS]
        while spec and spec[0].text == "__attribute__":
            spec = spec[match_bracket(spec, 1) + 1:]
        words = [t.text for t in spec]
        if "{" in words:
            k = words.index("{")
            union = "union" in words[:k]
            if "enum" in words[:k]:
                return SCALAR
            return self.struct_body(spec, k, match_bracket(spec, k), union, depth)
        if words and words[0] in ("struct", "union") and len(words) > 1:
            entry = self.structs.get(words[1])
            if entry is None:
                return None
            toks, open_at, close, union = entry
            return self.struct_body(toks, open_at, close, union, depth)
        if words and words[0] == "enum":
            return SCALAR
        names = [w for w in words if w not in ("signed", "unsigned", "short", "long", "int")]
        if not names:
            return SCALAR
        if names[0] in CHAR_TYPES:
            return CHAR
        if names[0] in self.typedefs:
            spec2, wraps = self.typedefs[names[0]]
            return self.apply(self.resolve_spec(spec2, depth + 1), wraps)
        if names[0] in ("float", "double", "_Bool", "bool", "void", "zref") or re.match(
                r"(u|s|uint|int|f)(8|16|32|64|128)(_t)?$|size_t$|uintptr_t$|intptr_t$|ptrdiff_t$|x[0-9]_[su]64$",
                names[0]):
            return SCALAR
        return None

    def apply(self, base, wraps):
        if base is None and not (wraps and wraps[0][0] == "pointer"):
            return None
        t = base
        for w in wraps:
            if w[0] == "pointer":
                t = POINTER
            else:
                count = self.evaluate(w[1]) if w[1] else None
                if w[1] and count is None:
                    return None
                t = CType("array", elem=t, count=count)
        return t

    def struct_body(self, toks, open_at, close, union, depth):
        members = []
        for decl in split_top(toks[open_at + 1:close], ";"):
            k = 0
            while k < len(decl) and decl[k].text in QUALIFIERS:
                k += 1
            if k < len(decl) and decl[k].text in ("struct", "union", "enum"):
                j = k + 1
                if j < len(decl) and decl[j].kind == "ident":
                    j += 1
                if j < len(decl) and decl[j].text == "{":
                    j = match_bracket(decl, j) + 1
                spec, rest = decl[:j], decl[j:]
            else:
                n = spec_length(decl)
                spec, rest = decl[:n], decl[n:]
            if not spec:
                continue
            base = self.resolve_spec(spec, depth + 1)
            if not rest:
                if base is None:
                    return None
                members.append((None, base))  # anonymous struct or union member
                continue
            for d in split_top(rest, ","):
                colon = [x.text for x in d].index(":") if any(x.text == ":" for x in d) else None
                if colon is not None and not any(x.kind == "ident" for x in d[:colon]):
                    continue  # an unnamed bit field takes no initializer
                name, wraps = self.declarator(d)
                t = self.apply(base, wraps)
                if t is None:
                    return None
                members.append((name, t))
        return CType("struct", members=members, union=union)


def statement_end(toks, i):
    depth = 0
    for j in range(i, len(toks)):
        if toks[j].kind != "punct":
            continue
        if toks[j].text in "({[":
            depth += 1
        elif toks[j].text in ")}]":
            depth -= 1
        elif toks[j].text == ";" and depth == 0:
            return j
    return len(toks) - 1


def spec_length(toks):
    """Number of tokens of the declaration specifiers at the start of a declaration."""
    k = 0
    seen_type = False
    while k < len(toks):
        t = toks[k]
        if t.text == "__attribute__":
            k = match_bracket(toks, k + 1) + 1
            continue
        if t.text in QUALIFIERS:
            k += 1
            continue
        if t.text in ("signed", "unsigned", "short", "long"):
            seen_type = True
            k += 1
            continue
        if t.text in ("struct", "union", "enum"):
            k += 2
            seen_type = True
            continue
        if t.kind == "ident" and (not seen_type or t.text in ("int", "char", "double")):
            seen_type = True
            k += 1
            continue
        break
    return k


class InitError(Exception):
    pass


def initializer_items(toks, open_at, close):
    """The elements of a braced initializer: (designator, ('brace', open, close) | ('expr', first, last))."""
    items = []
    k = open_at + 1
    while k < close:
        designator = None
        if toks[k].text == "." and k + 2 < close and toks[k + 2].text == "=":
            designator = ("field", toks[k + 1].text)
            k += 3
        elif toks[k].text == "[":
            end = match_bracket(toks, k)
            if end + 1 < close and toks[end + 1].text == "=":
                designator = ("index", toks[k + 1:end])
                k = end + 2
        if toks[k].text == "{":
            end = match_bracket(toks, k)
            items.append((designator, ("brace", k, end)))
            k = end + 1
        else:
            start = k
            depth = 0
            while k < close:
                c = toks[k]
                if c.kind == "punct" and c.text in "({[":
                    depth += 1
                elif c.kind == "punct" and c.text in ")}]":
                    depth -= 1
                elif c.text == "," and depth == 0:
                    break
                k += 1
            items.append((designator, ("expr", start, k - 1)))
        if k < close and toks[k].text == ",":
            k += 1
    return items


def walk_initializer(types, ctype, toks, open_at, close):
    """Every leaf of the braced initializer of an object of ctype: (first, last, path, leaf type)."""
    leaves = []

    def is_string(item):
        """A literal, a string macro or a marker of an earlier run, for a character array."""
        if item[0] != "expr":
            return False
        t = toks[item[1]]
        return t.kind == "string" or t.text == GU + "_TEXT_ARRAY" or t.text in STRING_MACROS

    def fill(t, items, i, path, elided):
        if t.kind == "array":
            index = 0
            while i < len(items) and (t.count is None or index < t.count):
                designator, item = items[i]
                if designator is not None:
                    if elided:
                        return i
                    if designator[0] != "index":
                        raise InitError("field designator in an array")
                    value = types.evaluate(designator[1])
                    if value is None:
                        raise InitError("designator index")
                    index = value
                i = element(t.elem, items, i, path + [("index", index)])
                index += 1
            return i
        if t.kind == "struct":
            members = t.members
            names = [mm[0] for mm in members]
            m = 0
            while i < len(items) and m < len(members):
                designator, item = items[i]
                if designator is not None:
                    if elided:
                        return i
                    if designator[0] != "field" or designator[1] not in names:
                        raise InitError("designator")
                    m = names.index(designator[1])
                name, mt = members[m]
                i = element(mt, items, i, path + ([("field", name)] if name else []))
                m += 1
                if t.union:
                    break
            return i
        raise InitError("not an aggregate")

    def element(t, items, i, path):
        designator, item = items[i]
        if item[0] == "brace":
            sub = initializer_items(toks, item[1], item[2])
            if t.aggregate():
                fill(t, sub, 0, path, False)
            elif sub:
                leaves.append((sub[0][1][1], sub[0][1][2], path, t))
            return i + 1
        if t.aggregate() and not (t.char_array() and is_string(item)):
            # The element's own braces are left out: it takes its members from the same list.
            rest = [(None, items[i][1])] + items[i + 1:]
            used = fill(t, rest, 0, path, True)
            return i + max(used, 1)
        leaves.append((item[1], item[2], path, t))
        return i + 1

    if ctype.aggregate():
        fill(ctype, initializer_items(toks, open_at, close), 0, [], False)
    else:
        items = initializer_items(toks, open_at, close)
        if items:
            leaves.append((items[0][1][1], items[0][1][2], [], ctype))
    return leaves


def cell_expression(name, path):
    out = name
    for kind, value in path:
        out += f".{value}" if kind == "field" else f"[{value}]"
    return out


# ---------------------------------------------------------------------------------------
# The model of the tree: literals, named string objects, their uses, tables




def enum_name(unit, key):
    return f"{GU}_TEXT_{unit.upper()}_{key.upper()}"


def parse_enum(name):
    m = ENUM_NAME.match(name)
    return (m.group(1).lower(), m.group(2).lower()) if m else None


def slug(data):
    words = re.findall(rb"[A-Za-z0-9]+", data)
    out = []
    for w in words:
        w = w.decode().lower()
        if any(name.replace(" ", "") in w for name in legal_scan.DENY_NAMES + legal_scan.DENY_LONG_MARKS):
            w = "name"
        if w in legal_scan.DENY_SHORT_NAMES:
            w = "name"
        out.append(w)
        if len("_".join(out)) >= 32 or len(out) >= 5:
            break
    text = "_".join(out)[:40].strip("_")
    if not text:
        text = "t" + format(fnv1a64(data) & 0xFFFFFFFF, "08x")
    elif text[0].isdigit():
        text = "n" + text
    return text


def fnv1a64(data):
    h = 0xCBF29CE484222325
    for b in data:
        h ^= b
        h = (h * 0x100000001B3) & 0xFFFFFFFFFFFFFFFF
    return h


def strip_bind_block(text):
    """The file without the cell list that an earlier run appended."""
    at = text.find(BIND_BEGIN)
    if at < 0:
        return text
    end = text.find(GU + "_TEXT_CELLS(", at)
    end = text.find("\n", end) + 1
    head = text[:at].rstrip("\n") + "\n"
    return head + text[end:]


class Named:
    """A file scope object that holds one string: const char name[] = "..." or const char *name = "..."."""

    def __init__(self, rel, lit, pointer, static):
        self.rel, self.lit, self.pointer, self.static = rel, lit, pointer, static
        self.name = lit.decl
        self.uses = []
        self.declarations = []
        self.cls = None
        self.reason = None


class Tree:
    def __init__(self, rules):
        self.rules = rules
        self.ported = ported_files()
        self.files = self.ported + included_headers(self.ported)
        self.includes = {rel: [r for r in (resolve_include(rel, m.group(1)) for m in re.finditer(
            r'^[ \t]*#[ \t]*include[ \t]+"([^"]+)"', read(os.path.join(ROOT, rel)), re.M)) if r]
            for rel in self.files}
        self.text = {rel: strip_bind_block(read(os.path.join(ROOT, rel))) for rel in self.files}
        collect_string_macros(self.text.values())
        first = {rel: analyse_file(rel, self.text[rel]) for rel in self.files}
        # Named string objects.
        self.named = {}          # (rel or None, name) -> Named. None for objects with external linkage.
        for rel in self.files:
            toks, lits, _ = first[rel]
            for lit in lits:
                if not (lit.decl and lit.path == [] and lit.function is None and not lit.mixed):
                    continue
                head = lit.head or []
                if "typedef" in head or not any(h in CHAR_TYPES for h in head):
                    continue
                static = "static" in head
                pointer = "*" in head
                if not pointer and toks[lit.first - 1].text != "=":
                    continue
                key = (rel if static else None, lit.decl)
                if key in self.named:
                    continue
                self.named[key] = Named(rel, lit, pointer, static)
        names = frozenset(name for _, name in self.named)
        self.analysis = {rel: analyse_file(rel, self.text[rel], names) for rel in self.files}
        # A local variable of the same name hides the object in its function.
        shadows = set()
        declared = collections.defaultdict(set)
        for rel in self.files:
            for ref in self.analysis[rel][2]:
                if ref.where == "declaration":
                    if ref.function is not None:
                        shadows.add((rel, ref.function, ref.name))
                    else:
                        declared[ref.name].add(rel)
        for rel in self.files:
            toks, lits, refs = self.analysis[rel]
            for ref in refs:
                if ref.marker or (rel, ref.function, ref.name) in shadows:
                    continue
                named = self.named.get((rel, ref.name))
                if named is None:
                    named = self.named.get((None, ref.name))
                    # Another file sees the object only through a declaration of its own or of
                    # a header it includes.
                    if named is None or (rel != named.rel and not self.sees(rel, ref.name, declared)):
                        continue
                if ref.where == "declaration":
                    if not (rel == named.rel and statement_start(toks, ref.first) == named.lit.decl_start):
                        named.declarations.append(ref)
                    continue
                named.uses.append(ref)
        headers = []
        for folder, _, names in os.walk(os.path.join(ROOT, "include")):
            for name in sorted(names):
                rel = os.path.relpath(os.path.join(folder, name), ROOT).replace(os.sep, "/")
                if name.endswith(".h") and rel not in self.analysis:
                    headers.append(tokenize(read(os.path.join(folder, name))))
        self.types = Types([self.analysis[rel][0] for rel in self.files] + headers)
        # Existing tables and the identifiers that the code uses.
        self.existing = {unit: read_table(os.path.join(TEXT_DIR, f"{unit}.{LANGUAGE}.txt")) for unit in UNITS}

    def sees(self, rel, name, declared, depth=0):
        if rel in declared[name]:
            return True
        if depth > 20:
            return False
        return any(self.sees(h, name, declared, depth + 1) for h in self.includes.get(rel, ()))

    def literal_scope(self, lit):
        return lit.function or lit.decl or lit.macro or "-"

    # -- classification

    def classify_place(self, item, data):
        """The class of a literal or a use by its place, without the per-string overrides."""
        if item.macro:
            return self.rules.classify_macro(item.rel, item.macro)
        if item.decl:
            return self.rules.classify_decl(item.rel, item.decl)
        if item.call:
            cls, why = self.rules.classify_call(item.call, item.arg, data)
            if cls:
                return cls, why
            # A literal inside a call inside another call: the outer calls decide.
            for callee, arg in item.calls[1:]:
                if callee is None:
                    continue
                cls, why = self.rules.classify_call(callee, arg, data)
                if cls:
                    return cls, why
            return None, None
        if item.where:
            return self.rules.classify_where(item.where.split(" ")[0] if item.where.startswith(
                ("sizeof", "_Static_assert", "__attribute__", "return", "case", "paren")) else item.where)
        return None, None

    def classify(self):
        self.named_of_literal = {}
        for named in self.named.values():
            self.named_of_literal[(named.rel, named.lit.start)] = named
        for named in self.named.values():
            lit = named.lit
            cls, why = self.rules.override(lit)
            if not cls:
                cls, why = self.rules.classify_object(named.rel, named.name, bool(named.uses))
            if not cls:
                classes = []
                for use in named.uses:
                    c, w = self.classify_place(use, lit.data)
                    classes.append(c)
                if not classes:
                    cls, why = None, "no use"
                elif None in classes:
                    cls, why = None, "a use without a rule"
                elif "text" in classes:
                    cls, why = "text", "used as text"
                elif "ident" in classes:
                    cls, why = "ident", "used as a name"
                else:
                    cls, why = "debug", "used in diagnostics"
            if not cls:
                cls, why = self.rules.classify_file(named.rel)
            named.cls, named.reason = cls, why
        self.literals = []
        for rel in self.files:
            toks, lits, refs = self.analysis[rel]
            for lit in lits:
                named = self.named_of_literal.get((rel, lit.start))
                if named is not None:
                    lit.cls, lit.reason = named.cls, f"object {named.name}: {named.reason}"
                    lit.named = named
                else:
                    lit.named = None
                    cls, why = self.rules.override(lit)
                    if not cls:
                        cls, why = self.classify_place(lit, lit.data)
                    if not cls:
                        cls, why = self.rules.classify_file(lit.rel)
                    lit.cls, lit.reason = cls, why
                if lit.cls == "text" and lit.mixed:
                    lit.cls, lit.reason = None, "text joined with a macro"
                self.literals.append(lit)

    def summary(self):
        counts = collections.Counter(lit.cls or "undecided" for lit in self.literals)
        return counts

    def name_problems(self):
        """Literals kept in the code that carry a name of the deny list."""
        out = []
        for lit in self.literals:
            if lit.cls in ("debug", "ident"):
                lowered = lit.data.lower()
                for name in legal_scan.DENY_NAMES + legal_scan.DENY_LONG_MARKS:
                    if name.encode() in lowered:
                        out.append((lit, name))
                for name in legal_scan.DENY_SHORT_NAMES:
                    if re.search(rb"(?<![a-z0-9])" + re.escape(name.encode()) + rb"(?![a-z0-9])", lowered):
                        out.append((lit, name))
        return out


def read_table(path):
    """The entries of a text table: key -> the literal pieces as written."""
    entries = {}
    if not os.path.exists(path):
        return entries
    with open(path, encoding="utf-8", errors="surrogateescape") as handle:
        for line in handle:
            line = line.rstrip("\n")
            if not line.strip() or line.startswith("#"):
                continue
            key, _, value = line.partition(" ")
            entries[key] = value.strip()
    return entries


# Operand bytes of the font's control codes 0 to 31 (spcode_0 of main/xgl_font.c). 255: the
# length follows from the operands (8: one flag byte at least, 21: the count byte plus one).
FONT_OPERANDS = (0, 1, 1, 1, 1, 1, 3, 0, 255, 0, 0, 0, 3, 1, 5, 3, 5, 6, 2, 2, 0, 255, 0, 7, 1, 1, 0, 1, 0, 0, 0, 0)


def cut_control_code(data):
    """The offset of a font control code whose operands run past the end of the text, or None.

    In the original such a string sat in a zero filled array, so the font read zeros as the
    missing operands. A text of the tables is followed by the next text instead, which the font
    would then read as operands and draw."""
    i = 0
    while i < len(data):
        code = data[i]
        if code < 32:
            size = FONT_OPERANDS[code]
            if size == 255:
                size = (data[i + 1] + 1) if code == 21 and i + 1 < len(data) else 1
            if size and i + size >= len(data):
                return i
            i += size + 1
        else:
            i += 2 if code >= 0x80 else 1
    return None


def table_control_problems():
    """Entries of the text tables that end inside a font control code."""
    out = []
    for unit in UNITS:
        for key, value in read_table(os.path.join(TEXT_DIR, f"{unit}.{LANGUAGE}.txt")).items():
            data = b"".join(decode_literal(p) for p in re.findall(r'"(?:\\.|[^"\\])*"', value))
            offset = cut_control_code(data)
            if offset is not None:
                out.append((unit, key, offset))
    return out


# ---------------------------------------------------------------------------------------
# Rewriting


class PassError(Exception):
    pass


class Table:
    """One text table: ordered entries key -> (spelling, origin file)."""

    def __init__(self, unit):
        self.unit = unit
        self.entries = collections.OrderedDict()

    def load(self, path):
        if not os.path.exists(path):
            return
        origin = None
        with open(path, encoding="utf-8", errors="surrogateescape") as handle:
            for line in handle:
                line = line.rstrip("\n")
                m = re.match(r"# (src/\S+|include/\S+)$", line)
                if m:
                    origin = m.group(1)
                    continue
                if not line.strip() or line.startswith("#"):
                    continue
                key, _, value = line.partition(" ")
                self.entries[key] = (value.strip(), origin)

    def data(self, key):
        spelling = self.entries[key][0]
        return b"".join(decode_literal(p) for p in re.findall(r'"(?:\\.|[^"\\])*"', spelling))

    def text(self):
        out = [f"# Game text of {TITLE}: unit {self.unit}, language {LANGUAGE}.",
               "# Each entry is an identifier, one space and the text as one or more C string literals",
               "# (the escapes of C, adjacent literals joined). A line that starts with # is a comment.",
               "# The file was made by tools/port/text_pass.py from the recovered source. A file of the",
               "# same path in a pack or folder mounted above the project pack replaces its entries one by one.", ""]
        origin = None
        for key, (spelling, where) in self.entries.items():
            if where != origin and where:
                if origin is not None:
                    out.append("")
                out.append(f"# {where}")
                origin = where
            out.append(f"{key} {spelling}")
        return "\n".join(out) + "\n"


def spelling_of(lit):
    parts = []
    for t in lit.pieces:
        if t.kind == "string":
            parts.append(t.text)
        else:
            parts.append(STRING_MACROS[t.text][1])
    return " ".join(parts)


def sanitize_key(key):
    key = key.lower()
    for name in legal_scan.DENY_NAMES + legal_scan.DENY_LONG_MARKS:
        key = key.replace(name.replace(" ", ""), "name")
    key = re.sub(r"[^a-z0-9_]", "_", key)
    key = "_".join("name" if word in legal_scan.DENY_SHORT_NAMES else word for word in key.split("_"))
    return re.sub(r"_+", "_", key).strip("_")


def stem_of(rel):
    return snake(os.path.splitext(os.path.basename(rel))[0])


class Edits:
    def __init__(self):
        self.items = []

    def add(self, start, end, text):
        self.items.append((start, end, text))

    def apply(self, source):
        items = []
        for start, end, text in set(self.items + orphan_comments(source, self.items)):
            # Removed lines between two empty lines take one of them along.
            whole = text == "" and (start == 0 or source[start - 1] == "\n") and source[end - 1:end] == "\n"
            if whole and (start == 0 or source[start - 2:start] == "\n\n") and source[end:end + 1] == "\n":
                end += 1
            items.append((start, end, text))
        items.sort(key=lambda e: (e[0], e[1]))
        for a, b in zip(items, items[1:]):
            if b[0] < a[1]:
                raise PassError(f"overlapping edits at offsets {a[0]} and {b[0]}")
        out = []
        pos = 0
        for start, end, text in items:
            out.append(source[pos:start])
            out.append(text)
            pos = end
        out.append(source[pos:])
        result = "".join(out)
        if "\n\n\n" not in source:
            # The removed lines leave at most one empty line, as in the formatted source.
            result = re.sub(r"\n{3,}", "\n\n", result)
        return result


def line_span(text, start, end):
    """The whole lines that hold [start, end), with the line break after them, or [start, end)
    when the lines hold something else too."""
    a = text.rfind("\n", 0, start) + 1
    b = text.find("\n", end)
    b = len(text) if b < 0 else b + 1
    if text[a:start].strip() or text[end:b].strip():
        return start, end
    return a, b


def orphan_comments(text, items):
    """Removals of the comments whose paragraph (the lines after the comment up to an empty
    line) goes entirely: a comment that describes removed objects or declarations."""
    starts = [0] + [m.end() for m in re.finditer(r"\n", text)]
    lines = [(starts[k], starts[k + 1] if k + 1 < len(starts) else len(text)) for k in range(len(starts))]
    removals = [(a, b) for a, b, new in items if new == ""]

    def removed(k):
        a, b = lines[k]
        return any(ra <= a and b <= rb for ra, rb in removals) and text[a:b].strip() != ""

    extra = []
    k = 0
    while k < len(lines):
        line = text[lines[k][0]:lines[k][1]].strip()
        if not (line.startswith("/*") or line.startswith("//")) or removed(k):
            k += 1
            continue
        first = k
        if line.startswith("/*"):
            while k < len(lines) and "*/" not in text[lines[k][0]:lines[k][1]]:
                k += 1
        else:
            while k + 1 < len(lines) and text[lines[k + 1][0]:lines[k + 1][1]].strip().startswith("//"):
                k += 1
        last = k
        k += 1
        paragraph = []
        while k < len(lines) and text[lines[k][0]:lines[k][1]].strip():
            paragraph.append(k)
            k += 1
        if paragraph and all(removed(p) for p in paragraph):
            extra.append((lines[first][0], lines[last][1], ""))
        k = paragraph[0] if paragraph else k
    return extra


class Planner:
    def __init__(self, tree):
        self.tree = tree
        self.tables = {unit: Table(unit) for unit in UNITS}
        for unit in UNITS:
            self.tables[unit].load(os.path.join(TEXT_DIR, f"{unit}.{LANGUAGE}.txt"))
        self.edits = collections.defaultdict(Edits)
        self.cells = collections.defaultdict(list)       # rel -> [(expression, enum, kind)]
        self.writable = collections.defaultdict(set)     # rel -> declaration start tokens to make writable
        self.key_of_data = {}                            # (unit, rel, data) -> key, for repeated literals
        self.moved = 0

    # -- identifiers

    def key_for(self, unit, base, data, origin, spelling, share=None):
        table = self.tables[unit]
        base = sanitize_key(base) or "text"
        if share is not None and share in self.key_of_data:
            return self.key_of_data[share]
        key = base
        n = 1
        while key in table.entries and table.data(key) != data:
            n += 1
            key = f"{base}_{n}"
        if key not in table.entries:
            table.entries[key] = (spelling, origin)
        if share is not None:
            self.key_of_data[share] = key
        return key

    # -- the plan

    def run(self):
        tree = self.tree
        for rel in tree.files:
            toks, lits, refs = tree.analysis[rel]
            for lit in lits:
                if lit.cls != "text":
                    continue
                if lit.named is not None:
                    self.named_object(lit.named)
                else:
                    self.literal(rel, toks, lit)
            for ref in refs:
                if ref.marker:
                    self.marker(rel, toks, ref)
        for rel in tree.files:
            self.plan_writable(rel)
        for rel in tree.files:
            self.finish_file(rel)

    def enum(self, unit, key):
        return enum_name(unit, key)

    def literal(self, rel, toks, lit):
        unit = unit_of(rel)
        stem = stem_of(rel)
        if lit.macro:
            key = self.key_for(unit, f"{stem}_{snake(lit.macro)}", lit.data, rel, spelling_of(lit))
            self.edits[rel].add(lit.start, lit.end, f"{G}_text({self.enum(unit, key)})")
            return
        words = slug(lit.data)
        in_table = lit.decl is not None and (lit.function is None or "static" in (lit.head or []))
        if in_table:
            # A cell of a table is named after the table, and the words of its text if it has any.
            table = f"{stem}_{snake(lit.decl)}" if "static" in (lit.head or []) else snake(lit.decl)
            base = table if re.fullmatch(r"t[0-9a-f]{8}", words) else f"{table}_{words}"
        else:
            base = f"{stem}_{words}"
        key = self.key_for(unit, base, lit.data, rel, spelling_of(lit), share=(unit, rel, lit.data))
        enum = self.enum(unit, key)
        if in_table:
            if lit.function is not None:
                raise PassError(f"{rel}:{lit.line}: text in a static table inside a function")
            self.cell(rel, toks, lit, enum)
            return
        self.edits[rel].add(lit.start, lit.end, f"{G}_text({enum})")

    def named_object(self, named):
        tree = self.tree
        rel = named.rel
        lit = named.lit
        toks = tree.analysis[rel][0]
        unit = unit_of(rel)
        base = f"{stem_of(rel)}_{snake(named.name)}" if named.static else snake(named.name)
        key = self.key_for(unit, base, lit.data, rel, spelling_of(lit))
        enum = self.enum(unit, key)
        head = lit.head or []
        whole_array = any(u.where == "sizeof" or (u.first > 0 and tree.analysis[u.rel][0][u.first - 1].text == "&"
                                                  and tree.analysis[u.rel][0][u.first + 1].text != "[")
                          for u in named.uses)
        if named.pointer:
            # const char *name = "...": the pointer stays and the table fills it.
            self.edits[rel].add(lit.start, lit.end, f"{GU}_TEXT_CELL({enum})")
            self.writable[rel].add(lit.decl_start)
            self.cells[rel].append((lit.start, named.name, enum, "pointer"))
        elif "const" not in head or whole_array:
            # The array stays with its size, the code writes into it or takes its size.
            # The table's string is copied into it.
            self.edits[rel].add(lit.start, lit.end, f"{GU}_TEXT_ARRAY({enum})")
            self.sized(rel, toks, lit)
            self.writable[rel].add(lit.decl_start)
            self.cells[rel].append((lit.start, named.name, enum, "array"))
        else:
            # The object goes, every use reads the table.
            start = toks[lit.decl_start].start
            end = statement_end_offset(toks, lit.last)
            a, b = line_span(tree.text[rel], start, end)
            self.edits[rel].add(a, b, "")
            for decl in named.declarations:
                dtoks = tree.analysis[decl.rel][0]
                dstart = statement_start(dtoks, decl.first)
                dend = statement_end_offset(dtoks, decl.first)
                if any(t.text == "," for t in dtoks[dstart:statement_end(dtoks, decl.first)]):
                    raise PassError(f"{decl.rel}:{decl.line}: {named.name} is declared with other names")
                a, b = line_span(tree.text[decl.rel], dtoks[dstart].start, dend)
                self.edits[decl.rel].add(a, b, "")
            for use in named.uses:
                utoks = tree.analysis[use.rel][0]
                if use.decl is not None and (use.function is None or "static" in (use.head or [])):
                    if use.function is not None:
                        raise PassError(f"{use.rel}:{use.line}: text in a static table inside a function")
                    self.cell(use.rel, utoks, use, enum)
                else:
                    self.edits[use.rel].add(use.start, use.end, f"{G}_text({enum})")
        self.moved += 1

    def sized(self, rel, toks, lit):
        """Gives `name[]` the size of its string, which the initializer no longer tells."""
        j = lit.first - 2
        if toks[j].text == "]" and toks[j - 1].text == "[":
            self.edits[rel].add(toks[j - 1].end, toks[j].start, str(len(lit.data) + 1))

    def marker(self, rel, toks, ref):
        if ref.decl is None or ref.function is not None and "static" not in (ref.head or []):
            raise PassError(f"{rel}:{ref.line}: a cell marker outside a table")
        self.cell(rel, toks, ref, ref.marker, existing=True)

    def cell(self, rel, toks, item, enum, existing=False):
        """A table cell filled from the text tables: the cell's expression and its kind."""
        tree = self.tree
        if item.decl_open is None:
            # name = "..." of a pointer outside the named objects, or the marker of a named
            # object of an earlier run (X1_TEXT_ARRAY for an array that keeps its size).
            kind = "array" if existing and item.name == GU + "_TEXT_ARRAY" else "pointer"
            if not existing:
                self.edits[rel].add(item.start, item.end, f"{GU}_TEXT_CELL({enum})")
            self.writable[rel].add(item.decl_start)
            self.cells[rel].append((item.start, item.decl, enum, kind))
            return
        leaves = self.leaves(rel, toks, item)
        first, last = item.first, item.last
        for lf, ll, path, ctype in leaves:
            if lf <= first <= ll:
                break
        else:
            raise PassError(f"{rel}:{item.line}: no cell of {item.decl} holds this element")
        expression = toks[lf:ll + 1]
        texts = [t.text for t in expression]
        target = toks[first:last + 1]
        # The cell is the literal, the object's name, a cast of the name, or a marker.
        if not (texts == [t.text for t in target] or (texts[0] == "(" and texts[-len(target):] == [t.text for t in target]
                                                     and ")" in texts)):
            raise PassError(f"{rel}:{item.line}: the cell of {item.decl} is the expression {' '.join(texts)}")
        kind = "array" if ctype.char_array() else "pointer"
        if ctype.kind not in ("pointer", "array") or (ctype.kind == "array" and not ctype.char_array()):
            raise PassError(f"{rel}:{item.line}: the cell of {item.decl} is not a pointer or a character array")
        if not existing:
            marker = GU + ("_TEXT_ARRAY" if kind == "array" else "_TEXT_CELL")
            self.edits[rel].add(toks[lf].start, toks[ll].end, f"{marker}({enum})")
        self.writable[rel].add(item.decl_start)
        self.cells[rel].append((toks[lf].start, cell_expression(item.decl, path), enum, kind))

    def leaves(self, rel, toks, item):
        cache = self.__dict__.setdefault("_leaves", {})
        key = (rel, item.decl_open)
        if key not in cache:
            start = item.decl_start
            open_at = item.decl_open
            eq = open_at - 1
            head = toks[start:eq]
            n = spec_length(head)
            name, wraps = self.tree.types.declarator(head[n:])
            base = self.tree.types.resolve_spec(head[:n])
            ctype = self.tree.types.apply(base, wraps) if base is not None else None
            if ctype is None:
                raise PassError(f"{rel}:{item.line}: the type of {item.decl} is not known to the pass")
            try:
                cache[key] = walk_initializer(self.tree.types, ctype, toks, open_at, match_bracket(toks, open_at))
            except InitError as error:
                raise PassError(f"{rel}:{item.line}: the initializer of {item.decl}: {error}")
        return cache[key]

    def plan_writable(self, rel):
        """Tables that the mount writes must not be constant, nor their declarations."""
        tree = self.tree
        toks = tree.analysis[rel][0]
        text = tree.text[rel]
        for start in sorted(self.writable[rel]):
            j = start
            while toks[j].text not in ("=", ";"):
                j += 1
            head = toks[start:j]
            stars = [k for k, t in enumerate(head) if t.text == "*"]
            if stars:
                drop = [t for t in head[stars[-1] + 1:] if t.text == "const"]
            else:
                drop = [t for t in head if t.text == "const"]
            for t in drop:
                end = t.end
                while end < len(text) and text[end] == " ":
                    end += 1
                self.edits[rel].add(t.start, end, "")
            if not stars and drop:
                bracket = next((k for k, t in enumerate(head) if t.text == "["), len(head))
                name = next(t.text for t in reversed(head[:bracket]) if t.kind == "ident")
                self.unconst_declarations(name, rel)

    def finish_file(self, rel):
        tree = self.tree
        text = tree.text[rel]
        new_text = self.edits[rel].apply(text) if rel in self.edits else text
        cells = self.cells.get(rel)
        if cells:
            seen = set()
            lines = [BIND_BEGIN, f"static const {GU}TextCell {G}_text_cells[] = {{"]
            for _, expression, enum, kind in sorted(cells):
                if (expression, enum) in seen:
                    continue
                seen.add((expression, enum))
                macro = GU + ("_TEXT_ARRAY_CELL" if kind == "array" else "_TEXT_POINTER_CELL")
                lines.append(f"    {macro}({expression}, {enum}),")
            lines += ["};", f"{GU}_TEXT_CELLS({G}_text_cells)"]
            new_text = new_text.rstrip("\n") + "\n\n" + "\n".join(lines) + "\n"
        if (G + "_text(" in new_text or GU + "_TEXT_" in new_text) and f'#include "{G}_text.h"' not in new_text:
            new_text = add_include(new_text)
        tree.new_text[rel] = new_text

    def unconst_declarations(self, name, owner):
        for rel in self.tree.files:
            toks = self.tree.analysis[rel][0]
            for k, t in enumerate(toks):
                if t.text != name or t.kind != "ident" or not is_declaration(toks, k):
                    continue
                start = statement_start(toks, k)
                if start in self.writable[rel] and rel == owner:
                    continue
                for h in toks[start:k]:
                    if h.text == "const":
                        end = h.end
                        while self.tree.text[rel][end] == " ":
                            end += 1
                        self.edits[rel].add(h.start, end, "")


def statement_end_offset(toks, i):
    return toks[statement_end(toks, i)].end


def add_include(text):
    """The file with #include "x1_text.h" after its last include line of the leading block."""
    last = None
    for m in re.finditer(r'^[ \t]*#[ \t]*include[^\n]*\n', text, re.M):
        before = text[:m.start()]
        code = re.sub(r"/\*.*?\*/|//[^\n]*|^[ \t]*#[^\n]*$", "", before, flags=re.S | re.M)
        if code.strip():
            break
        last = m
    line = f'#include "{G}_text.h"\n'
    if last is None:
        return line + text
    return text[:last.end()] + line + text[last.end():]


def write_ids(tables):
    """The identifier header: one enumerator per entry, and the key data that x1_text.c reads."""
    lines = [f"/* Identifiers of the game text tables (games/{G}/text). Made by tools/port/text_pass.py",
             " * from the tables: do not edit. An identifier names an entry of the table of its unit. */",
             f"#ifndef {GU}_TEXT_IDS_H", f"#define {GU}_TEXT_IDS_H", "", f"typedef enum {GU}TextId {{"]
    keys = []
    # A unit that holds no text has no table, and the program does not look for one.
    units = [unit for unit in UNITS if tables[unit].entries]
    for unit in units:
        for key in sorted(tables[unit].entries):
            lines.append(f"    {enum_name(unit, key)},")
            keys.append((unit, key, tables[unit].data(key)))
    lines += [f"    {GU}_TEXT_COUNT", f"}} {GU}TextId;", "", f"#ifdef {GU}_TEXT_KEYS",
              f"/* For each identifier: its unit (an index into {G}_text_units), the FNV-1a hash of",
              " * \"<unit>.<key>\" and the conversions of the string when it is a format. */",
              f"static const char *const {G}_text_units[] = {{" + ", ".join(f'"{u}"' for u in units) + "};",
              f"static const {GU}TextKey {G}_text_keys[{GU}_TEXT_COUNT] = {{"]
    for unit, key, data in keys:
        spec = conversions(data)
        lines.append(f"    {{{units.index(unit)}, 0x{fnv1a64(f'{unit}.{key}'.encode()):016x}ull, \"{spec}\"}},")
    lines += ["};", "#endif", "", "#endif", ""]
    return "\n".join(lines)


def format_changed_lines(path, old, new):
    """The new text with the lines the pass changed formatted by the repository's clang-format
    configuration, so that a long line it made is wrapped like the code around it. The rest of
    the file stays as it is. Without clang-format the text is returned as it is."""
    import difflib
    import shutil
    import subprocess
    tool = shutil.which("clang-format")
    if not tool:
        return new
    ranges = []
    matcher = difflib.SequenceMatcher(None, old.splitlines(), new.splitlines(), autojunk=False)
    for op, _, _, j1, j2 in matcher.get_opcodes():
        if op in ("replace", "insert") and j2 > j1:
            ranges.append(f"--lines={j1 + 1}:{j2}")
    if not ranges:
        return new
    result = subprocess.run([tool, "--style=file", f"--assume-filename={path}"] + ranges,
                            input=new.encode("utf-8", errors="surrogateescape"), capture_output=True, check=True)
    return result.stdout.decode("utf-8", errors="surrogateescape")


def apply(tree):
    tree.new_text = {}
    planner = Planner(tree)
    try:
        planner.run()
    except PassError as error:
        print(f"not applied: {error}")
        return 1
    changed = 0
    for rel in tree.files:
        path = os.path.join(ROOT, rel)
        if tree.new_text[rel] != read(path) and rel in FROZEN:
            print(f"not applied: the pass would change {rel}, which it must not change")
            return 1
    for rel in tree.files:
        path = os.path.join(ROOT, rel)
        old = read(path)
        new = tree.new_text[rel]
        if new != old:
            new = format_changed_lines(path, old, new)
        if new != old:
            write(path, new)
            changed += 1
    os.makedirs(TEXT_DIR, exist_ok=True)
    for unit in UNITS:
        table = planner.tables[unit]
        path = os.path.join(TEXT_DIR, f"{unit}.{LANGUAGE}.txt")
        if table.entries:
            if not os.path.exists(path) or read(path) != table.text():
                write(path, table.text())
    ids = write_ids(planner.tables)
    if not os.path.exists(IDS_HEADER) or read(IDS_HEADER) != ids:
        write(IDS_HEADER, ids)
    total = sum(len(t.entries) for t in planner.tables.values())
    print(f"{changed} files rewritten, {total} table entries in {sum(1 for t in planner.tables.values() if t.entries)}"
          " tables")
    return 0


# ---------------------------------------------------------------------------------------
# Commands


def print_summary(tree):
    counts = tree.summary()
    moved_objects = sum(1 for n in tree.named.values() if n.cls == "text")
    print(f"string literals: {len(tree.literals)}")
    print(f"  moved to the text tables: {counts['text']} ({moved_objects} of them named objects)")
    print(f"  kept as debug messages:   {counts['debug']}")
    print(f"  kept as paths and names:  {counts['ident']}")
    print(f"  undecided:                {counts['undecided']}")
    problems = tree.name_problems()
    for lit, name in problems:
        print(f"name check: {lit.rel}:{lit.line} kept as {lit.cls} carries the name '{name}'")
    print(f"name check of the kept strings: {len(problems)} problem(s)")
    cut = table_control_problems()
    for unit, key, offset in cut:
        print(f"control code check: {unit}.{key} ends inside the font control code at byte {offset}: keep it in"
              " its zero filled array in the code (an ident rule)")
    print(f"control code check of the text tables: {len(cut)} problem(s)")
    entries = sum(len(read_table(os.path.join(TEXT_DIR, f"{unit}.{LANGUAGE}.txt"))) for unit in UNITS)
    print(f"entries in the text tables before this run: {entries}")
    unused = [number for number in tree.rules.lines if number not in tree.rules.used]
    # On a tree where the pass ran, the rules of the text it moved have nothing left to decide.
    if unused and counts["text"]:
        print(f"rules that decided nothing (lines): {' '.join(map(str, unused))}")
    return counts["undecided"] == 0 and not problems and not cut


def list_literals(tree, want):
    for lit in tree.literals:
        cls = lit.cls or "undecided"
        if want and cls != want:
            continue
        print(f"{lit.rel}:{lit.line}\t{cls}\t{lit.label()}\t{lit.function or '-'}\t{lit.reason}\t"
              f"{encode_literal(lit.data)[:90]}")
        if lit.named is not None and cls == "undecided":
            for use in lit.named.uses:
                print(f"    use {use.rel}:{use.line}\t{use.label()}\t{use.function or '-'}")


def main():
    if len(sys.argv) > 2 and sys.argv[1] == "--game" and sys.argv[2] in GAMES:
        configure(sys.argv[2])
        del sys.argv[1:3]
    if len(sys.argv) < 2 or sys.argv[1] not in ("report", "apply", "list"):
        print(__doc__)
        return 2
    tree = Tree(Rules(RULES))
    tree.classify()
    if sys.argv[1] == "list":
        list_literals(tree, sys.argv[2] if len(sys.argv) > 2 else None)
        return 0
    ok = print_summary(tree)
    if sys.argv[1] == "report":
        return 0 if ok else 1
    if not ok:
        print("not applied: every literal must be decided, the kept strings must carry no name and no text may end"
              " inside a font control code")
        return 1
    return apply(tree)


if __name__ == "__main__":
    sys.exit(main())
