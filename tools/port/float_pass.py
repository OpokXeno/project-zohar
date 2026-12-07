#!/usr/bin/env python3
"""Finds the float operations of a game's code whose result on the host can differ from the
console's, and rewrites them to the console's rules (engine/zgs_console_float.h).

The console's float units have no infinity and no NaN: x / 0 is the largest float, the square
root takes the magnitude of its argument, a conversion to an integer saturates. The game's
threads round toward zero on the host, so an overflow gives the largest float there too, and
once every operation that can make an infinity or a NaN follows the console's rules, every
value stays a number. This pass looks at the compiler's syntax tree of every file of the
build list, so a division inside a macro or behind a typedef is found as well:

  div      a float division whose divisor is not shown to be other than zero
  sqrt     a square root whose argument is not shown to be zero or more
  libm     asinf, acosf and fmodf, whose results outside their domain the console's library
           computes as 0 / 0 in the float unit
  double   arithmetic in double precision and its conversion back to float, which the console's
           library computed in software and rounded to nearest, while the game's threads round
           toward zero (ZGS_DOUBLE of engine/zgs_compat.h)
  convert  a float converted to an unsigned integer, or to one narrower than int. The compiler
           flags of the game code make every conversion to int saturate as the console's does;
           these types are converted through it

A divisor is shown to be other than zero when it is a constant, when the division stands in the
branch of a test of that divisor, or when a rule of tools/port/<game>_float_rules.txt says so:

    nonzero <file> <function or *> <divisor, a regular expression>   # the reason
    skip    <file> <function or *>                                   # the reason

Usage:
    float_pass.py --game x2 [--build build/dev] report [FILE...]    status 1 when a site is left
    float_pass.py --game x2 [--build build/dev] rewrite [FILE...]   rewrites what it can
    float_pass.py --game x2 [--build build/dev] list [FILE...]      every site, the safe ones too

A site inside the text of a macro is not rewritten, it is listed with "by hand".
"""
import argparse
import bisect
import concurrent.futures
import fnmatch
import json
import multiprocessing
import os
import re
import shlex
import subprocess
import sys

REPO = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.setrecursionlimit(1000000)

WIDE_SIGNED = {"int", "long", "long long"}
EXACT_CALLS = {"fabs", "__builtin_fabs", "fptodp", "litodp", "zgs_fptodp", "zgs_litodp"}
DOUBLE_LIBM = {"sqrt", "sin", "cos", "tan", "atan", "atan2", "pow", "acos", "asin", "exp", "log", "fabs", "floor", "ceil",
               "fmod", "atof", "__builtin_fabs", "__builtin_sqrt"}
LIBM = {"asinf": "zgs_console_asin", "acosf": "zgs_console_acos", "fmodf": "zgs_console_fmod"}
ROOTS = {"__builtin_sqrtf": "zgs_console_sqrt", "sqrtf": "zgs_console_library_sqrt"}


DOUBLE_OPS = {"+", "-", "*", "/", "+=", "-=", "*=", "/="}


class Loc:
    """A place in a file: the file, the offset, the end of its token and whether it stands in
    the text of a macro."""

    __slots__ = ("file", "start", "end", "macro")

    def __init__(self, file, start, end, macro):
        self.file, self.start, self.end, self.macro = file, start, end, macro


class Tree:
    """The syntax tree of one file. The dump names a file only where it changes from the place
    written before, so the whole tree is read in order once."""

    def __init__(self, root):
        self.file = None
        self.constants = {}
        self.root = root
        self.annotate(root)

    def place(self, d, outer=None):
        if "spellingLoc" in d or "expansionLoc" in d:
            spelling = self.place(d.get("spellingLoc", {}))
            expansion = self.place(d.get("expansionLoc", {}))
            if d.get("expansionLoc", {}).get("isMacroArgExpansion") and spelling:
                return Loc(spelling.file, spelling.start, spelling.end, False)
            if expansion:
                return Loc(expansion.file, expansion.start, expansion.end, True)
            return None
        if "file" in d:
            self.file = d["file"]
        if "offset" not in d:
            return None
        return Loc(self.file, d["offset"], d["offset"] + d.get("tokLen", 0), False)

    def annotate(self, node):
        stack = [node]
        while stack:
            node = stack.pop()
            loc = node.get("loc")
            if loc:
                node["_loc"] = self.place(loc)
            rng = node.get("range")
            if rng:
                node["_begin"] = self.place(rng.get("begin", {}))
                node["_end"] = self.place(rng.get("end", {}))
            kind = node.get("kind")
            inner = node.get("inner")
            if kind == "VarDecl" and inner and node.get("init") and "const" in node.get("type", {}).get("qualType", ""):
                self.constants[node["id"]] = inner[-1]
            elif kind == "EnumConstantDecl":
                self.constants[node["id"]] = inner[0] if inner else None
            if inner:
                stack.extend(reversed([c for c in inner if isinstance(c, dict)]))

    def value(self, node, depth=0):
        """The value of a constant expression, or None. 1 stands for a value known only as not zero."""
        if not node or depth > 40:
            return None
        kind = node.get("kind")
        inner = [c for c in node.get("inner", []) if isinstance(c, dict)]
        if kind in ("IntegerLiteral", "FloatingLiteral", "CharacterLiteral", "ConstantExpr") and "value" in node:
            try:
                return float(node["value"])
            except ValueError:
                return None
        if kind == "UnaryExprOrTypeTraitExpr":
            return None
        if kind in ("ParenExpr", "ImplicitCastExpr", "CStyleCastExpr", "ConstantExpr") and inner:
            return self.value(inner[-1], depth + 1)
        if kind == "UnaryOperator" and node.get("opcode") in ("-", "+") and inner:
            value = self.value(inner[0], depth + 1)
            return None if value is None else (-value if node["opcode"] == "-" else value)
        if kind == "BinaryOperator" and node.get("opcode") in ("+", "-", "*", "/") and len(inner) == 2:
            a, b = self.value(inner[0], depth + 1), self.value(inner[1], depth + 1)
            if a is None or b is None or (node["opcode"] == "/" and b == 0):
                return None
            return {"+": a + b, "-": a - b, "*": a * b, "/": a / b if b else 0.0}[node["opcode"]]
        if kind == "DeclRefExpr":
            decl = node.get("referencedDecl", {})
            if decl.get("id") in self.constants:
                return self.value(self.constants[decl["id"]], depth + 1)
        return None


def desugared(node):
    t = node.get("type", {})
    return t.get("desugaredQualType", t.get("qualType", "")).replace("const ", "").replace("volatile ", "").strip()


def children(node):
    return [c for c in node.get("inner", []) if isinstance(c, dict)]


def strip(node):
    while node.get("kind") in ("ParenExpr", "ImplicitCastExpr") and children(node):
        node = children(node)[-1]
    return node


def normal(text):
    return re.sub(r"\s+", "", text)


class Site:
    def __init__(self, kind, rel, line, function, text, detail, by_hand, edits, safe):
        self.kind, self.rel, self.line, self.function, self.text = kind, rel, line, function, text
        self.detail, self.by_hand, self.edits, self.safe = detail, by_hand, edits, safe


class Scan:
    def __init__(self, tree, root, rules):
        self.tree, self.root, self.rules = tree, root, rules
        self.texts, self.lines, self.sites, self.seen, self.order, self.wraps = {}, {}, [], set(), 0, {}

    def text_of(self, path):
        if path not in self.texts:
            with open(path, "rb") as handle:
                data = handle.read()
            self.texts[path] = data
            self.lines[path] = [0] + [m.end() for m in re.finditer(rb"\n", data)]
        return self.texts[path]

    def span(self, node):
        """(file, start, end, macro) of a node, a call of a macro with its arguments included."""
        a, b = node.get("_begin"), node.get("_end")
        if not a or not b or a.file != b.file or not a.file:
            return None
        end = b.end
        data = self.text_of(a.file)
        call = re.compile(rb"\s*\(")
        # A place inside the text of a macro: an expression that only ends or begins with the name
        # of a constant is an expression of the file.
        macro = a.macro and b.macro and a.start == b.start or a.macro and bool(call.match(data, a.end)) \
            or b.macro and bool(call.match(data, b.end))
        if b.macro:
            match = call.match(data, end)
            if match:
                depth, i = 1, match.end()
                while depth and i < len(data):
                    depth += {0x28: 1, 0x29: -1}.get(data[i], 0)
                    i += 1
                end = i
        return a.file, a.start, end, macro

    def source(self, node):
        s = self.span(node)
        return self.text_of(s[0])[s[1]:s[2]].decode("utf-8", "replace") if s else ""

    def rule(self, rel, function, divisor=None):
        for verb, pattern, name, regex in self.rules:
            if not fnmatch.fnmatch(rel, pattern) or not fnmatch.fnmatch(function, name):
                continue
            if verb == "skip" or (divisor is not None and re.fullmatch(regex, normal(divisor))):
                return True
        return False

    @staticmethod
    def core(text):
        """The variable behind casts, parentheses and the conversion calls of the games."""
        text = normal(text)
        while True:
            before = text
            text = re.sub(r"^\((?:float|f32|int|s32|unsignedint)\)", "", text)
            match = re.fullmatch(r"(?:x\d_I2F)?\((.*)\)", text)
            if match and re.fullmatch(r"[\w.>\[\]-]*", match.group(1)):
                text = match.group(1)
            if text == before:
                return text

    def says(self, test, d, positive):
        """Whether a term of a test holds only for a d other than zero (positive), or holds for
        every d of zero."""
        while test.startswith("(") and test.endswith(")") and ")" not in test[1:-1].split("(")[0]:
            test = test[1:-1]
        match = re.fullmatch(r"(.+?)(!=|==|<=|>=|<|>)(.+)", test)
        if not match:
            return positive and self.core(test) == d or not positive and test.startswith("!") and self.core(test[1:]) == d
        left, op, right = self.core(match.group(1)), match.group(2), self.core(match.group(3))
        if right == d:
            left, right, op = right, left, {"<": ">", ">": "<", "<=": ">=", ">=": "<="}.get(op, op)
        number = re.fullmatch(r"(-?[\d.]+(?:e-?\d+)?)f?", right, re.I)
        if left != d or not number:
            return False
        k = float(number.group(1))
        if positive:
            return op == "!=" and k == 0 or op == ">" and k >= 0 or op == ">=" and k > 0 or op == "==" and k != 0 or op == "<" and k <= 0
        return op == "==" and k == 0 or op == "<=" and k >= 0 or op == "<" and k > 0

    def guarded(self, divisor, ancestors):
        """Whether the code around a division tests its divisor: the branch or the loop it stands in,
        or a statement before it that leaves, or gives the divisor a value, when it is zero."""
        d = self.core(divisor)
        if not re.fullmatch(r"[A-Za-z_][\w.>\[\]-]*", d):
            return False
        written = re.compile(r"(?<![\w.>])" + re.escape(d) + r"(?:[-+*/]?=(?!=)|\+\+|--)")
        for at in range(len(ancestors) - 1, -1, -1):
            parent, child = ancestors[at]
            kind, parts = parent.get("kind"), children(parent)
            if kind in ("ConditionalOperator", "IfStmt") and len(parts) > 1 and parts[1] is child:
                if any(self.says(t, d, True) for t in normal(self.source(parts[0])).split("&&")):
                    return not written.search(normal(self.source(child)))
            if kind == "ForStmt" and child is (parts[-1] if parts else None) and len(parts) >= 3:
                head = normal(self.source(parts[0]))
                match = re.search(r"(?:^|;|,)(\w+)=0;?$", head)
                test = normal(self.source(parts[1])) if len(parts) > 2 else ""
                if match and test == match.group(1) + "<" + d and not written.search(normal(self.source(child))):
                    return True
            if kind == "CompoundStmt":
                before = parts[: [p is child for p in parts].index(True)]
                for i in range(len(before) - 1, -1, -1):
                    statement = before[i]
                    text = normal(self.source(statement))
                    inner = children(statement)
                    if statement.get("kind") == "IfStmt" and len(inner) >= 2:
                        if any(self.says(t, d, False) for t in normal(self.source(inner[0])).split("||")):
                            last_node = inner[1]
                            while last_node and last_node.get("kind") == "CompoundStmt":
                                stmts = children(last_node)
                                last_node = stmts[-1] if stmts else None
                            if last_node:
                                last_kind = last_node.get("kind")
                                raw_last = self.source(last_node).strip().rstrip(";").strip()
                                last = normal(raw_last)
                                value = re.fullmatch(re.escape(d) + r"=(-?[\d.]+(?:e-?\d+)?)f?", last, re.I)
                                if (last_kind in ("ReturnStmt", "ContinueStmt", "BreakStmt", "GotoStmt")
                                        or re.match(r"(return|continue|break|goto)\b", raw_last)
                                        or (value and float(value.group(1)) != 0)):
                                    return True
                    if written.search(text):
                        return False
                if written.search(normal(self.source(child))) and child.get("kind") != "CompoundStmt":
                    pass
            if kind == "FunctionDecl":
                break
        return False

    def square_sum(self, node):
        """Whether an expression is a sum of squares, magnitudes or constants of zero or more."""
        node = strip(node)
        kind = node.get("kind")
        value = self.tree.value(node)
        if value is not None:
            return value >= 0
        if kind == "BinaryOperator":
            a, b = children(node)
            if node["opcode"] == "+":
                return self.square_sum(a) and self.square_sum(b)
            if node["opcode"] == "*":
                left, right = normal(self.source(strip(a))), normal(self.source(strip(b)))
                return bool(left) and left == right and "(" not in left or self.square_sum(a) and self.square_sum(b)
        if kind == "CallExpr":
            return self.callee(node) in ("fabsf", "__builtin_fabsf", "fabs")
        return False

    def callee(self, node):
        c = strip(children(node)[0]) if children(node) else {}
        return c.get("referencedDecl", {}).get("name", "")

    def add(self, kind, node, function, detail, edits, safe):
        s = self.span(node)
        if not s:
            return
        path, start, end, macro = s
        if kind == "double" and self.wrapped(path, start):
            return
        rel = os.path.relpath(path, self.root)
        if rel.startswith(".."):
            return
        key = (kind, path, start, end)
        if key in self.seen:
            return
        self.seen.add(key)
        line = bisect.bisect_right(self.lines[path] if path in self.lines else (self.text_of(path), self.lines[path])[1], start)
        text = re.sub(r"\s+", " ", self.text_of(path)[start:end].decode("utf-8", "replace"))
        if self.rule(rel, function):
            safe = "rule"
        by_hand = edits is None
        self.order += 1
        # A width above zero marks a closing (see apply).
        edits = [] if by_hand else [(path, (e[0], e[1], e[2], 0 if e[3] > 0 else 1, self.order)) for e in edits]
        self.sites.append(Site(kind, rel, line, function, text, detail, by_hand, edits, safe))

    def visit(self, node, function, ancestors, inside=False):
        kind = node.get("kind")
        if kind == "FunctionDecl":
            function = node.get("name", "")
        inner = children(node)
        if kind in ("BinaryOperator", "CompoundAssignOperator") and node.get("opcode") in ("/", "/=") and len(inner) == 2:
            self.division(node, inner, function, ancestors)
        elif kind == "CallExpr":
            self.call(node, inner, function)
        elif node.get("castKind") == "FloatingToIntegral":
            self.conversion(node, inner, function)
        if not inside and (kind in ("BinaryOperator", "CompoundAssignOperator") and node.get("opcode") in DOUBLE_OPS
                           or kind == "CallExpr" and self.callee(node) in DOUBLE_LIBM or node.get("castKind") == "FloatingCast"):
            inside = self.double(node, inner, function)
        for child in inner:
            self.visit(child, function, ancestors + [(node, child)] if len(ancestors) < 400 else ancestors, inside and kind != "StmtExpr")

    def division(self, node, inner, function, ancestors):
        compound = node["opcode"] == "/="
        result = node.get("computeResultType", {}) if compound else node.get("type", {})
        if result.get("desugaredQualType", result.get("qualType", "")).replace("const ", "") not in ("float",):
            return
        a, b = self.span(inner[0]), self.span(inner[1])
        whole = self.span(node)
        if not a or not b or not whole:
            return
        divisor = self.source(inner[1])
        rel = os.path.relpath(whole[0], self.root)
        value = self.tree.value(inner[1])
        safe = None
        if value is not None and value != 0:
            safe = "constant"
        elif self.guarded(divisor, ancestors):
            safe = "guarded"
        elif self.rule(rel, function, divisor):
            safe = "rule"
        edits = None
        data = self.text_of(whole[0])
        if a[0] == b[0] == whole[0] and whole[1] == a[1] and whole[2] == b[2] and a[2] <= b[1]:
            between = data[a[2]:b[1]].decode("utf-8", "replace").strip()
            if between == ("/=" if compound else "/"):
                width = whole[2] - whole[1]
                if not compound:
                    edits = [(a[1], a[1], "zgs_console_div(", -width), (a[2], b[1], ", ", 0), (b[2], b[2], ")", width)]
                else:
                    target = data[a[1]:a[2]].decode("utf-8", "replace")
                    if not re.search(r"\+\+|--|\(", target) and desugared(inner[0]) == "float":
                        edits = [(a[2], b[1], " = zgs_console_div(" + target + ", ", 0), (b[2], b[2], ")", width)]
        self.add("div", node, function, divisor, edits, safe)

    def wrapped(self, path, start):
        """Whether a place stands inside a ZGS_DOUBLE or ZGS_DOUBLE_TO_FLOAT of the file."""
        if path not in self.wraps:
            data, spans = self.text_of(path), []
            for match in re.finditer(rb"\bZGS_DOUBLE(?:_TO_FLOAT)?\(", data):
                depth, i = 1, match.end()
                while depth and i < len(data):
                    depth += {0x28: 1, 0x29: -1}.get(data[i], 0)
                    i += 1
                spans.append((match.start(), i))
            self.wraps[path] = spans
        return any(a <= start < b for a, b in self.wraps[path])

    def call(self, node, inner, function):
        name = self.callee(node)
        if name not in LIBM and name not in ROOTS:
            return
        safe = None
        if name in ROOTS and len(inner) == 2 and self.square_sum(inner[1]):
            safe = "squares"
        if name == "fmodf" and len(inner) == 3 and self.tree.value(inner[2]):
            safe = "constant"
        c = self.span(inner[0])
        edits = None
        if c and not c[3] and self.text_of(c[0])[c[1]:c[2]].decode() == name:
            edits = [(c[1], c[2], LIBM.get(name) or ROOTS[name], 0)]
        self.add("libm" if name in LIBM else "sqrt", node, function, name, edits, safe)

    def exact(self, node):
        """Whether a double is a float, or a change of the sign of one, so that nothing is rounded."""
        node = strip(node)
        kind = node.get("kind")
        inner = children(node)
        if desugared(node) == "float" or kind in ("IntegerLiteral", "FloatingLiteral") or "int" in desugared(node):
            return True
        if kind == "BinaryOperator" and node.get("opcode") == "-" and self.tree.value(inner[0]) == 0:
            return self.exact(inner[1])
        if kind in ("UnaryOperator", "CStyleCastExpr") and inner:
            return self.exact(inner[-1])
        return kind == "CallExpr" and self.callee(node) in EXACT_CALLS and self.exact(inner[1])

    def mixed(self, node):
        """Whether an expression holds arithmetic on floats or a call of the game."""
        kind = node.get("kind")
        if kind == "BinaryOperator" and node.get("opcode") in DOUBLE_OPS and desugared(node) == "float":
            if self.tree.value(node) is None:
                return True
        if kind == "CallExpr" and self.callee(node) not in DOUBLE_LIBM and self.callee(node) not in EXACT_CALLS:
            return True
        return any(self.mixed(c) for c in children(node))

    def double(self, node, inner, function):
        """Arithmetic in double precision, and its conversion back to float: the console's library
        computed both in software and rounded to nearest. The outermost such expression is wrapped."""
        if self.tree.value(node) is not None:
            return False
        kind, cast = node.get("kind"), node.get("castKind")
        if kind == "CompoundAssignOperator":
            if node.get("computeResultType", {}).get("qualType", "") == "double":
                self.add("double", node, function, "", None, None)
                return True
            return False
        if cast == "FloatingCast":
            if desugared(node) != "float" or desugared(inner[0]) != "double":
                return False
            operand, name = inner[0], "ZGS_DOUBLE_TO_FLOAT"
        else:
            if desugared(node) != "double":
                return False
            operand, name = node, "ZGS_DOUBLE"
        if self.callee(strip(operand)) in ("zgs_dptofp",) or self.exact(operand):
            return cast != "FloatingCast" or self.exact(operand)
        s, whole = self.span(operand), self.span(node)
        if not s or not whole:
            return False
        edits = None
        if not whole[3] and not self.mixed(operand):
            width = whole[2] - whole[1]
            if operand.get("kind") == "ParenExpr":
                edits = [(whole[1], s[1], name, 0)]
            else:
                edits = [(whole[1], s[1], name + "(", -width), (s[2], s[2], ")", width)]
        self.add("double", node, function, "", edits, None)
        return True

    def conversion(self, node, inner, function):
        target = desugared(node)
        if target in WIDE_SIGNED or not inner:
            return
        if self.tree.value(inner[0]) is not None:
            return
        source = inner[0]
        s, whole = self.span(source), self.span(node)
        if not s or not whole:
            return
        unsigned = target.startswith("unsigned") or target in ("bool", "_Bool")
        edits = None
        if not s[3] and s[0] == whole[0]:
            width = s[2] - s[1]
            helper = "zgs_console_to_ulong" if target in ("unsigned long", "unsigned long long") else "zgs_console_to_uint"
            opening = helper + "(" if unsigned else "(int)("
            if desugared(source) == "float" and target not in ("bool", "_Bool"):
                edits = [(s[1], s[1], opening, -width), (s[2], s[2], ")", width)]
                if strip_paren(source) and unsigned:
                    edits = [(s[1], s[1], helper, -width)]
                elif strip_paren(source):
                    edits = [(s[1], s[1], "(int)", -width)]
            elif desugared(source) == "double" and target in ("char", "signed char", "unsigned char", "short", "unsigned short"):
                edits = [(s[1], s[1], "(int)", -width)] if strip_paren(source) else [(s[1], s[1], "(int)(", -width), (s[2], s[2], ")", width)]
        self.add("convert", node, function, target, edits, None)


def strip_paren(node):
    return node.get("kind") == "ParenExpr"


def load_rules(game):
    path = os.path.join(REPO, "tools", "port", game + "_float_rules.txt")
    rules = []
    if os.path.exists(path):
        with open(path, encoding="utf-8") as handle:
            for number, line in enumerate(handle, 1):
                body, _, reason = line.partition("#")
                parts = body.split()
                if not parts:
                    continue
                if not reason.strip() or parts[0] not in ("nonzero", "skip") or len(parts) != (4 if parts[0] == "nonzero" else 3):
                    sys.exit(f"{path}:{number}: not 'nonzero FILE FUNCTION REGEX # reason' or 'skip FILE FUNCTION # reason'")
                rules.append((parts[0], parts[1], parts[2], parts[3] if len(parts) == 4 else ""))
    return rules


def split_command(text):
    """The words of a command line of the build list, by the rules of the system that wrote it."""
    if os.name != "nt":
        return shlex.split(text)
    import ctypes
    from ctypes import wintypes
    argv = ctypes.windll.shell32.CommandLineToArgvW
    argv.restype = ctypes.POINTER(wintypes.LPWSTR)
    count = ctypes.c_int()
    words = argv(text, ctypes.byref(count))
    result = [words[i] for i in range(count.value)]
    ctypes.windll.kernel32.LocalFree(words)
    return result


def scan(job):
    entry, root, rules = job
    command = entry.get("arguments") or split_command(entry["command"])
    cleaned, skip = [], 0
    for word in command:
        if skip:
            skip -= 1
            continue
        if word in ("-o", "-MF", "-MT", "-MQ"):
            skip = 1
            continue
        if word == "-c" or word.startswith("-M"):
            continue
        cleaned.append(word)
    command = cleaned
    run = subprocess.run(command + ["-fsyntax-only", "-Xclang", "-ast-dump=json"], cwd=entry["directory"], capture_output=True)
    if run.returncode:
        return entry["file"], None, run.stderr.decode("utf-8", "replace")[-2000:]
    tree = Tree(json.loads(run.stdout))
    found = Scan(tree, root, rules)
    for node in tree.root.get("inner", []):
        begin = node.get("_begin")
        if begin and begin.file and os.path.realpath(os.path.join(entry["directory"], begin.file)).startswith(root + os.sep):
            found.visit(node, "", [])
    for site in found.sites:
        site.rel = os.path.normpath(site.rel)
    return entry["file"], found.sites, ""


def apply(edits):
    """Edits are (start, end, text, class, order): class 0 closes an expression, class 1 opens one or
    replaces text. At one place the closings come first, the inner one first, then the openings, the
    outer one first. Order is the place of the expression in the tree, the outer one before the inner."""
    by_file = {}
    for path, edit in edits:
        by_file.setdefault(path, []).append(edit)
    for path, items in by_file.items():
        with open(path, "rb") as handle:
            data = handle.read()
        out, at = [], 0
        for start, end, text, cls, order in sorted(items, key=lambda e: (e[0], e[3], -e[4] if e[3] == 0 else e[4])):
            if start < at:
                sys.exit(f"{path}: two edits overlap at {start}")
            out += [data[at:start], text.encode()]
            at = end
        out.append(data[at:])
        with open(path, "wb") as handle:
            handle.write(b"".join(out))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--game", required=True)
    parser.add_argument("--build", default=os.path.join(REPO, "build", "dev"))
    parser.add_argument("--jobs", type=int, default=min(6, os.cpu_count() or 1))
    parser.add_argument("command", choices=("report", "rewrite", "list"))
    parser.add_argument("files", nargs="*")
    args = parser.parse_args()
    root = os.path.realpath(os.path.join(REPO, "games", args.game))
    rules = load_rules(args.game)
    with open(os.path.join(args.build, "compile_commands.json"), encoding="utf-8") as handle:
        entries = {e["file"]: e for e in json.load(handle)}
    jobs = []
    for path, entry in sorted(entries.items()):
        real = os.path.realpath(path)
        if not real.startswith(os.path.join(root, "src") + os.sep):
            continue
        if args.files and not any(real.endswith(f) for f in args.files):
            continue
        jobs.append((entry, root, rules))
    if not jobs:
        sys.exit("no file of the game is in the build list")
    sites, failed = {}, 0
    # Windows has no fork: the jobs carry what they need, so a fresh process does as well.
    context = multiprocessing.get_context("fork" if "fork" in multiprocessing.get_all_start_methods() else "spawn")
    with concurrent.futures.ProcessPoolExecutor(args.jobs, mp_context=context) as pool:
        for path, found, error in pool.map(scan, jobs, chunksize=4):
            if found is None:
                failed += 1
                print(f"{path}: the compiler does not accept it\n{error}")
                continue
            for site in found:
                sites.setdefault((site.kind, site.rel, site.line, site.text, tuple(e[:3] for _, e in site.edits)), site)
    ordered = sorted(sites.values(), key=lambda s: (s.rel, s.line))
    left = [s for s in ordered if not s.safe]
    if args.command == "rewrite":
        apply([e for s in left for e in s.edits])
        print(f"rewritten: {sum(1 for s in left if s.edits)}")
        left = [s for s in left if s.by_hand]
    shown = ordered if args.command == "list" else left
    for s in shown:
        print(f"{s.rel}:{s.line}: {s.kind}{' by hand' if s.by_hand else ''}{' [' + s.safe + ']' if s.safe else ''}: {s.function}: {s.text[:140]}")
    counts = {}
    for s in ordered:
        key = (s.kind, s.safe or "left")
        counts[key] = counts.get(key, 0) + 1
    print(f"{len(jobs)} files, " + ", ".join(f"{k} {v}: {n}" for (k, v), n in sorted(counts.items())))
    sys.exit(1 if failed or (args.command != "list" and left) else 0)


if __name__ == "__main__":
    main()
