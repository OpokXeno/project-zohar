#!/usr/bin/env python3
"""Makes the English texts of the original's developer tools (games/x1/port/x1_debug_text_table.inc).

  x1_debug_text_gen.py write [--report FILE]   writes the table, prints the report
  x1_debug_text_gen.py check                   fails when the table is out of date or a pair is wrong
  x1_debug_text_gen.py report                  prints the report only

The labels of the original's debug menus, event tools, editors, pause pages and test programs
are Japanese text in EUC-JP, kept in the game code as string literals (the text pass classes
them debug or ident, tools/port/x1_text_pass.py). The game sources carry beside such a literal
a comment with its English meaning, in the form

    /* JP: <the Japanese>
     * EN: <the English> */

or a comment that ends with a line "EN: <the English>". This tool finds every literal that
holds Japanese (kana, kanji or half width kana outside the font's control codes), pairs it with
the comment just before it, and writes the pairs. The program looks a text up by its exact
bytes when the setting game.x1.debug.english is on (games/x1/port/x1_debug_text.c).

A pair is made from the comment like this: the font control codes and the white space at the
start and at the end of the original are kept around the English, and a written "\\n" in the
comment is a line break. The English must then be printable ASCII without # (a # selects a
glyph by number in the font's wide mode) and backslash, may hold the original's two-byte
symbols (button glyphs), and must have exactly the original's printf conversions, line breaks
and control codes in the same order: the arguments of the call are the original's. A pair that
fails or a literal without a comment takes its English from tools/port/x1_debug_text_overrides.txt
(lines of two C string literals: the original's bytes, then the English), which also replaces
the English of a comment where the wording needs another layout. A literal with neither is an
error of the check.

The report lists the literals without a comment (their English comes from the overrides), the
overrides that no literal uses, the texts wider than the original, and the pairs refused.
"""
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, HERE)
import x1_text_pass as tp  # noqa: E402

TABLE = os.path.join(REPO, "games", "x1", "port", "x1_debug_text_table.inc")
OVERRIDES = os.path.join(HERE, "x1_debug_text_overrides.txt")

# Operand bytes of each font control code (spcode_0 of xgl_font.c). 255: the length depends on
# the operands (8: a flag byte selects parameters of x1_spCodeParameterSizeTable, 21: a count).
SPCODE = [0, 1, 1, 1, 1, 1, 3, 0, 255, 0, 0, 0, 3, 1, 5, 3, 5, 6, 2, 2, 0, 255, 0, 7, 1, 1, 0, 1, 0, 0, 0, 0]
POSITION_PARAMETERS = [2, 2, 3, 2, 2, 0, 0, 0]
# The characters the English may use: printable ASCII without # and backslash.
ALLOWED_ASCII = set(range(0x20, 0x7F)) - {ord("#"), ord("\\")}
CONVERSION = re.compile(rb"%[-+ #0]*(?:\*|\d+)?(?:\.(?:\*|\d+))?(?:hh|h|ll|l|j|z|t|L)?[a-zA-Z%]")
COMMENT = re.compile(r"/\*.*?\*/|//[^\n]*", re.S)


def code_size(data, i):
    code = data[i]
    size = SPCODE[code]
    if size == 255:
        if code == 8:
            flags = data[i + 1] if i + 1 < len(data) else 0
            size = 1 + sum(POSITION_PARAMETERS[bit] for bit in range(8) if flags >> bit & 1)
        else:
            size = (data[i + 1] if i + 1 < len(data) else 0) + 1
    return size


def font_text(data):
    """The bytes the font reads: control codes with their operands, which may be zero, up to the
    first zero byte outside them (the lookup of x1_debug_text.c measures a text the same way)."""
    i = 0
    while i < len(data) and data[i] != 0:
        i += 1 + code_size(data, i) if data[i] < 0x20 else 1
    return data[:i]


def missing_operands(data):
    """The operand bytes the text's last control code reads past the end of the literal. The
    ruby code (24) at the end of YajimaTest's ruby label takes the literal's terminating zero as
    its operand, and the original's array holds a second zero behind it that ends the text. The
    English carries that operand as an explicit zero, so that the font stops at its own end
    instead of reading the bytes stored behind it."""
    i = 0
    while i < len(data):
        if data[i] < 0x20 and data[i] != 0x0A:
            n = code_size(data, i)
            if i + 1 + n > len(data):
                return i + 1 + n - len(data)
            i += 1 + n
        else:
            i += 1
    return 0


def pieces(data):
    """The text as (kind, bytes): control (a font control code with its operands, or a line
    break), conversion, ascii, wide (one two-byte character), kana (one half width kana)."""
    out = []
    i = 0
    while i < len(data):
        b = data[i]
        if b == 0x0A:
            out.append(("control", data[i:i + 1]))
            i += 1
        elif b < 0x20:
            n = code_size(data, i)
            out.append(("control", data[i:i + 1 + n]))
            i += 1 + n
        elif b == 0x25:
            m = CONVERSION.match(data, i)
            if m:
                out.append(("conversion", m.group()))
                i = m.end()
            else:
                out.append(("ascii", data[i:i + 1]))
                i += 1
        elif b < 0x80:
            out.append(("ascii", data[i:i + 1]))
            i += 1
        elif b == 0x8E:
            out.append(("kana", data[i:i + 2]))
            i += 2
        else:
            out.append(("wide", data[i:i + 2]))
            i += 2
    return out


def is_japanese_char(kind, ch):
    if kind == "kana":
        return True
    if kind != "wide" or len(ch) < 2:
        return False
    lead, trail = ch[0], ch[1]
    if lead in (0xA4, 0xA5) or lead >= 0xB0:
        return True
    # The prolonged sound mark and the iteration marks are kana text too.
    return lead == 0xA1 and trail in (0xBC, 0xB3, 0xB4, 0xB5, 0xB6, 0xB9)


def has_japanese(data):
    return any(is_japanese_char(kind, ch) for kind, ch in pieces(data))


def skeleton(data):
    """What the English must keep from the original: conversions and control codes in order."""
    return [ch for kind, ch in pieces(data) if kind in ("control", "conversion")]


def width(data):
    """Character cells of the text without its conversions. The debug print draws an ASCII
    character in a cell as wide as a two-byte character's (the font's wide ASCII mode), so each
    character counts one."""
    return sum(1 for kind, _ in pieces(data) if kind in ("ascii", "wide", "kana"))


def widest_line(data):
    return max(width(line) for line in data.split(b"\n"))


def decode(data):
    return data.decode("euc_jp", errors="backslashreplace")


def check_english(original, english):
    """None when the English may replace the original, else the reason."""
    for kind, ch in pieces(english):
        if kind == "ascii" and ch[0] not in ALLOWED_ASCII:
            return f"character {ch!r} is not drawn by the debug font or has a meaning in it"
        if kind in ("wide", "kana") and is_japanese_char(kind, ch):
            return f"Japanese character {decode(ch)!r} left in the English"
    if skeleton(original) != skeleton(english):
        return (f"conversions and control codes differ: original {[c for c in skeleton(original)]}, "
                f"English {[c for c in skeleton(english)]}")
    return None


def from_comment(original, comment_english):
    """The English of a comment put into the original's frame: its leading and trailing font
    control codes and white space are kept, a written \\n is a line break."""
    english = comment_english.replace("\\n", "\n").encode("ascii", errors="replace")
    parts = pieces(original)
    head = b""
    for kind, ch in parts:
        if kind == "control" or ch in (b" ",):
            head += ch
        else:
            break
    tail = b""
    for kind, ch in reversed(parts[len(pieces(head)):]):
        if kind == "control" or ch in (b" ",):
            tail = ch + tail
        else:
            break
    english = english.strip(b" ")
    if english.startswith(b"\n") and head.endswith(b"\n"):
        english = english.lstrip(b"\n")
    if english.endswith(b"\n") and tail.startswith(b"\n"):
        english = english.rstrip(b"\n")
    return head + english + tail


def comment_english(text):
    m = re.search(r"(?:^|\n)\s*(?:/\*|\*|//)?\s*EN:\s*(.*?)\s*(?:\*/)?\s*$", text, re.S)
    if not m:
        return None
    lines = [re.sub(r"^\s*(?:\*|//)\s?", "", line).strip() for line in m.group(1).split("\n")]
    return " ".join(line for line in lines if line)


def read_overrides():
    pairs = {}
    order = []
    with open(OVERRIDES, encoding="utf-8") as handle:
        for number, line in enumerate(handle, 1):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            literals = re.findall(r'"(?:\\.|[^"\\])*"', line)
            if len(literals) != 2:
                raise SystemExit(f"{OVERRIDES}:{number}: a line holds two C string literals")
            original, english = (tp.decode_literal(lit) for lit in literals)
            if original in pairs:
                raise SystemExit(f"{OVERRIDES}:{number}: the original is listed twice")
            pairs[original] = (english, number)
            order.append(original)
    return pairs


def collect():
    """Every literal of the game code that holds Japanese, with the English of its comment."""
    tree = tp.Tree(tp.Rules(tp.RULES))
    tree.classify()
    found = []
    for lit in tree.literals:
        lit.data = font_text(lit.data)
        if lit.cls not in ("debug", "ident") or not has_japanese(lit.data):
            continue
        text = tree.text[lit.rel]
        before = None
        last = None
        for m in COMMENT.finditer(text, 0, lit.start):
            last = m
        if last is not None:
            between = text[last.end():lit.start]
            # The comment belongs to the literal when only the start of its statement, its
            # declaration or its macro lies between them, and no other literal.
            if ";" not in between and '"' not in between and between.count("\n") <= 2:
                before = comment_english(last.group())
        found.append((lit, before))
    return tree, found


def build():
    tree, found = collect()
    overrides = read_overrides()
    used = set()
    pairs = {}        # original -> (english, source)
    order = []
    no_comment = []   # (lit, english or None)
    refused = []      # (lit, english, reason)
    conflicts = []
    for lit, comment in found:
        original = lit.data
        candidate = None
        source = None
        if original in overrides:
            candidate, _ = overrides[original]
            source = "override" if comment is None else "override of a comment"
            used.add(original)
        elif comment:
            candidate = from_comment(original, comment)
            source = "comment"
            problem = check_english(original, candidate)
            if problem:
                refused.append((lit, candidate, problem))
                candidate = None
        if comment is None:
            no_comment.append((lit, candidate))
        if candidate is None:
            continue
        problem = check_english(original, candidate)
        if problem:
            refused.append((lit, candidate, problem))
            continue
        if original in pairs:
            if pairs[original][0] != candidate:
                conflicts.append((lit, candidate, pairs[original][0]))
            continue
        pairs[original] = (candidate, source, lit)
        order.append(original)
    unused = [o for o in overrides if o not in used]
    missing = [lit for lit, _ in found if lit.data not in pairs]
    problems = names_and_collisions(pairs)
    return pairs, order, no_comment, refused, conflicts, unused, missing, problems, overrides


def names_and_collisions(pairs):
    """English that carries a denied name, and originals that are also game text of the text
    tables (their lookup would change the game's own text)."""
    import legal_scan
    out = []
    table_strings = set()
    for unit in tp.UNITS:
        for key, spelled in tp.read_table(os.path.join(tp.TEXT_DIR, f"{unit}.{tp.LANGUAGE}.txt")).items():
            try:
                pieces_ = re.findall(r'"(?:\\.|[^"\\])*"', spelled)
                table_strings.add(b"".join(tp.decode_literal(p) for p in pieces_))
            except ValueError:
                pass
    for original, (english, _, lit) in pairs.items():
        lowered = english.lower()
        for name in legal_scan.DENY_NAMES + legal_scan.DENY_LONG_MARKS:
            if name.encode() in lowered:
                out.append(f"{lit.rel}:{lit.line}: the English carries a denied name")
        for name in legal_scan.DENY_SHORT_NAMES:
            if re.search(rb"(?<![a-z0-9])" + re.escape(name.encode()) + rb"(?![a-z0-9])", lowered):
                out.append(f"{lit.rel}:{lit.line}: the English carries a denied name")
        if original in table_strings:
            out.append(f"{lit.rel}:{lit.line}: the original is also a text of the game text tables")
        if english in table_strings and len(english) >= 6:
            out.append(f"{lit.rel}:{lit.line}: the English {english!r} is a text of the game text tables")
    return out


def render(pairs, order):
    lines = [
        "/* The English texts of the original's developer tools, by the exact bytes of the",
        " * original's Japanese text (x1_debug_text.c). Made by tools/port/x1_debug_text_gen.py from",
        " * the EN comments of the game sources and tools/port/x1_debug_text_overrides.txt: do not",
        " * edit, run the tool. */",
    ]
    rel = None
    for original in order:
        english, source, lit = pairs[original]
        if lit.rel != rel:
            rel = lit.rel
            lines.append(f"/* {rel} */")
        english = english + b"\0" * missing_operands(original)
        lines.append(f"X1_DEBUG_TEXT({tp.encode_literal(original)}, {tp.encode_literal(english)})")
    return "\n".join(lines) + "\n"


def report(result, out):
    pairs, order, no_comment, refused, conflicts, unused, missing, problems, overrides = result
    from_comments = sum(1 for o in order if pairs[o][1] == "comment")
    from_overrides = sum(1 for o in order if pairs[o][1] == "override")
    reworded = [o for o in order if pairs[o][1] == "override of a comment"]
    print(f"pairs: {len(order)} ({from_comments} from comments, {len(reworded)} from the overrides in place of"
          f" a comment's wording, {from_overrides} from the overrides without a comment)", file=out)
    print(f"comments whose wording the overrides replace (to fit the original's cells or its glyphs):", file=out)
    for original in reworded:
        english, _, lit = pairs[original]
        print(f"  {lit.rel}:{lit.line}\t{decode(original)!r}\t-> {english.decode('euc_jp', 'backslashreplace')!r}", file=out)
    print(f"literals without a translation comment: {len(no_comment)}", file=out)
    for lit, english in no_comment:
        print(f"  {lit.rel}:{lit.line}\t{decode(lit.data)!r}\t-> {english.decode('ascii', 'backslashreplace') if english else 'MISSING'!r}", file=out)
    print("texts wider than the original (character cells of the widest line, conversions not counted):", file=out)
    for original in order:
        english, _, lit = pairs[original]
        if widest_line(english) > widest_line(original):
            print(f"  {lit.rel}:{lit.line}\t{widest_line(original)} -> {widest_line(english)}\t{english!r}", file=out)
    print(f"pairs refused: {len(refused)}", file=out)
    for lit, english, reason in refused:
        print(f"  {lit.rel}:{lit.line}\t{decode(lit.data)!r}\t{english!r}: {reason}", file=out)
    print(f"same original, other English (the first is kept): {len(conflicts)}", file=out)
    for lit, english, kept in conflicts:
        print(f"  {lit.rel}:{lit.line}\t{english!r} (kept {kept!r})", file=out)
    print(f"overrides that no literal uses: {len(unused)}", file=out)
    for original in unused:
        print(f"  line {overrides[original][1]}: {decode(original)!r}", file=out)
    print(f"Japanese literals without English: {len(missing)}", file=out)
    for lit in missing:
        print(f"  {lit.rel}:{lit.line}\t{decode(lit.data)!r}\t{tp.encode_literal(lit.data)}", file=out)
    print(f"name and game text problems: {len(problems)}", file=out)
    for problem in problems:
        print(f"  {problem}", file=out)


def main():
    if len(sys.argv) < 2 or sys.argv[1] not in ("write", "check", "report"):
        print(__doc__)
        return 2
    result = build()
    pairs, order, no_comment, refused, conflicts, unused, missing, problems, _ = result
    text = render(pairs, order)
    if sys.argv[1] == "report":
        report(result, sys.stdout)
        return 0
    if sys.argv[1] == "write":
        if "--report" in sys.argv:
            with open(sys.argv[sys.argv.index("--report") + 1], "w", encoding="utf-8") as handle:
                report(result, handle)
        else:
            report(result, sys.stdout)
        tp.write(TABLE, text)
        print(f"wrote {os.path.relpath(TABLE, REPO)}: {len(order)} pairs")
        return 0 if not (refused or missing or unused or problems) else 1
    current = tp.read(TABLE) if os.path.exists(TABLE) else ""
    ok = True
    if current != text:
        print(f"{os.path.relpath(TABLE, REPO)} is out of date: run tools/port/x1_debug_text_gen.py write")
        ok = False
    for label, items in (("refused", refused), ("without English", missing), ("unused overrides", unused),
                         ("name or game text problems", problems)):
        if items:
            print(f"{len(items)} {label}: run tools/port/x1_debug_text_gen.py report")
            ok = False
    print(f"debug text check: {len(order)} pairs, {'ok' if ok else 'FAILED'}")
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
