#!/usr/bin/env python3
"""Legal scans of the repository and of built programs.

  legal_scan.py source [root]      scans the tracked source tree
  legal_scan.py binary [--text <folder>]... <file>...   scans built executables

The source scan fails on:
  - files that are disc data by their first bytes (packed game files, console
    executables, program streams, console image formats, disc images)
  - headers and call prefixes of the console's development kit
  - assembly source files
It also reports the number of inline assembly statements. That number does not
fail the scan.

The binary scan fails on title, publisher and character names inside the program, on
imports of network functions and, with --text, on any string of the game text tables in
the folder that the program holds as a whole string of its own (the text
lives in the project data pack, not in the program). Strings shorter than six bytes or
with fewer than three letters are not looked for, they match words of the code by chance.

The words searched for are stored here in a shifted form so that this script
does not trip its own scan and no such name sits in the repository in clear.
"""
import os
import re
import subprocess
import sys


def unshift(text):
    return "".join(chr(ord(c) - 1) for c in text)


# Names that must not appear in a released program (stored shifted by one).
DENY_NAMES = [unshift(w) for w in ("yfoptbhb", "obndp", "npopmjuitpgu", "npopmjui!tpgu", "tpoz!dpnqvufs", "lpt.npt")]
# Short marks that must not appear either (stored shifted by one). A short name can occur by
# chance in binary data, so it only counts as a word inside a run of printable characters.
DENY_SHORT_NAMES = [unshift(w) for w in ("qt3", "qtuxp")]
DENY_LONG_MARKS = [unshift(w) for w in ("qmbztubujpo",)]
# Prefixes and headers of the development kit (stored shifted by one).
SDK_CALL = re.compile(r"\b(" + "|".join(unshift(w) for w in ("tdf", "Tdf", "TDF`")) + r")[A-Z_][A-Za-z0-9_]*")
SDK_HEADERS = [unshift(w) for w in (
    "fflfsofm/i", "mjchsbqi/i", "mjcewq/i", "mjcqbe/i", "mjcdewe/i", "tjgsqd/i", "tjgefw/i", "mjcnd/i",
    "mjctes/i", "mjcjqv/i", "mjcnqfh/i", "mjcqd/i", "mjcwv1/i", "mjchq/i", "fftsfht/i", "mjcqlu/i",
)]
NETWORK_IMPORTS = {
    "socket", "connect", "bind", "listen", "accept", "getaddrinfo", "gethostbyname", "recvfrom", "sendto",
    "WSAStartup", "curl_easy_init", "SSL_connect",
}
# First bytes of files that can only come from a disc or a console.
MAGIC = [
    (b"ARX\x00", "packed game file"),
    (b"\x7fELF\x01\x01\x01\x00\x00\x00\x00\x00\x00\x00\x00\x00\x02\x00\x08\x00", "console executable"),
    (b"\x00\x00\x01\xba", "program stream"),
    (b"TIM2", "console image"),
    (b"FPK\x00", "motion pack"),
    (b"MComprHD", "compressed disc image"),
    (b"CISO", "compressed disc image"),
    (b"ZISO", "compressed disc image"),
]
ASSEMBLY_EXT = (".s", ".S", ".asm", ".vsm", ".dsm")
INLINE_ASM = re.compile(r"\b(__asm__|__asm|asm)\b\s*(__volatile__|volatile)?\s*\(")
TEXT_EXT = (".c", ".h", ".cpp", ".hpp", ".cc", ".inc", ".py", ".cmake", ".txt", ".md", ".json", ".yml", ".wgsl", ".toml")
SKIP_DIRS = {".git", "build", "out", "plan", "_cache"}
# Absolute paths of the machine that runs the scan do not belong in tracked files: its home
# folder (the checkout usually lies below it), the checkout itself, and per-user temporary
# folders (a name and a user number joined by a dash under /tmp). Paths of the original's
# development host inside the game code are data and do not match.
USER_TEMP_PATH = re.compile(r"/tmp/[A-Za-z_]+-[0-9]+\b")


def machine_paths(root):
    paths = {os.path.abspath(root)}
    home = os.path.expanduser("~")
    if home and home not in ("/", "~") and len(home.strip("/").split("/")) >= 2:
        paths.add(home.rstrip("/") + "/")
    return sorted(paths, key=len, reverse=True)


def tracked_files(root):
    try:
        out = subprocess.run(["git", "-C", root, "ls-files"], capture_output=True, text=True, check=True).stdout
        files = [line for line in out.splitlines() if line]
        if files:
            return files
    except (subprocess.CalledProcessError, FileNotFoundError):
        pass
    files = []
    for folder, dirs, names in os.walk(root):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for name in names:
            files.append(os.path.relpath(os.path.join(folder, name), root))
    return files


def load_ported(root):
    ported = set()
    for game in ("x1", "x2", "x3"):
        path = os.path.join(root, "games", game, "PORT_STATUS.txt")
        if os.path.exists(path):
            with open(path, encoding="utf-8") as handle:
                for line in handle:
                    line = line.strip()
                    if line and not line.startswith("#"):
                        ported.add(f"games/{game}/{line}")
    return ported


def scan_source(root):
    problems = []
    inline_asm = 0
    backlog_sdk = 0
    ported = load_ported(root)
    own_paths = machine_paths(root)
    for rel in tracked_files(root):
        path = os.path.join(root, rel)
        if not os.path.isfile(path):
            continue
        with open(path, "rb") as handle:
            head = handle.read(32)
        for magic, what in MAGIC:
            if head.startswith(magic):
                problems.append(f"{rel}: looks like disc data ({what})")
        if rel.endswith(ASSEMBLY_EXT):
            problems.append(f"{rel}: assembly source file")
        if os.path.getsize(path) == 0x163B0 or rel.lower().endswith((".iso", ".chd", ".cso", ".zso", ".pss", ".ipu")):
            problems.append(f"{rel}: has the size or the extension of disc or save data")
        if not rel.endswith(TEXT_EXT):
            continue
        # Copied game code that is not ported yet still names what it called on the console.
        # Those names are counted as backlog. A ported file must have none.
        parts = rel.split("/")
        backlog = len(parts) > 3 and parts[0] == "games" and parts[2] in ("src", "include", "reference") and rel not in ported
        with open(path, encoding="utf-8", errors="replace") as handle:
            for number, line in enumerate(handle, 1):
                if SDK_CALL.search(line):
                    if backlog:
                        backlog_sdk += 1
                    else:
                        problems.append(f"{rel}:{number}: development kit name '{SDK_CALL.search(line).group(0)}'")
                for header in SDK_HEADERS:
                    if header in line and "#include" in line:
                        problems.append(f"{rel}:{number}: development kit header '{header}'")
                found = next((p for p in own_paths if p in line), None) or USER_TEMP_PATH.search(line)
                if found:
                    found = found if isinstance(found, str) else found.group(0)
                    problems.append(f"{rel}:{number}: absolute path of the build machine '{found}'")
                if rel.endswith((".c", ".h", ".cpp", ".hpp", ".inc")) and INLINE_ASM.search(line):
                    inline_asm += 1
    for problem in problems:
        print(problem)
    print(f"inline assembly statements: {inline_asm}")
    print(f"development kit names in game files not ported yet: {backlog_sdk} line(s)")
    print(f"source scan: {len(problems)} problem(s)")
    return 1 if problems else 0


C_ESCAPES = {"n": 10, "t": 9, "r": 13, "a": 7, "b": 8, "f": 12, "v": 11, "e": 27, "\\": 92, '"': 34, "'": 39, "?": 63}


def decode_c_literal(body):
    """The bytes of the inside of one C string literal."""
    out = bytearray()
    raw = body.encode("utf-8", errors="surrogateescape")
    i = 0
    while i < len(raw):
        c = raw[i]
        i += 1
        if c != 0x5C:
            out.append(c)
            continue
        n = chr(raw[i])
        i += 1
        if n == "x":
            j = i
            while j < len(raw) and chr(raw[j]) in "0123456789abcdefABCDEF":
                j += 1
            out.append(int(raw[i:j], 16) & 0xFF)
            i = j
        elif n in "01234567":
            j = i
            while j < len(raw) and j < i + 2 and chr(raw[j]) in "01234567":
                j += 1
            out.append(int(raw[i - 1:j], 8) & 0xFF)
            i = j
        else:
            out.append(C_ESCAPES[n])
    return bytes(out)


def table_strings(folders):
    """The strings of the text tables in the folders: (table, key, bytes)."""
    for folder in folders:
        for name in sorted(os.listdir(folder)):
            if not name.endswith(".txt"):
                continue
            with open(os.path.join(folder, name), encoding="utf-8", errors="surrogateescape") as handle:
                for line in handle:
                    line = line.rstrip("\n")
                    if not line.strip() or line.startswith("#"):
                        continue
                    key, _, value = line.partition(" ")
                    pieces = re.findall(r'"((?:\\.|[^"\\])*)"', value)
                    yield name, key, b"".join(decode_c_literal(p) for p in pieces)


# Plain English words that a linked third party library (the debug panels) holds as its own
# strings: a table text with exactly these bytes is not a trace of the game in the program.
LIBRARY_WORDS = {b"Selection", b"Result"}


def scan_binary(paths, text_folders=()):
    problems = []
    moved = {}
    for table, key, data in table_strings(text_folders):
        # A text with font control codes holds zero bytes: each run between them is a string.
        for piece in data.split(b"\0"):
            if piece not in LIBRARY_WORDS and len(piece) >= 6 and sum(1 for b in piece if b < 0x80 and chr(b).isalpha()) >= 3:
                moved.setdefault(piece, f"{table}:{key}")
    for path in paths:
        with open(path, "rb") as handle:
            data = handle.read()
        if moved:
            strings = set(data.split(b"\0"))
            for piece, where in sorted(moved.items(), key=lambda item: item[1]):
                if piece in strings:
                    problems.append(f"{path}: holds the text {where} of the text tables")
        lowered = data.lower()
        # Names as plain bytes and as 16-bit characters.
        for name in DENY_NAMES:
            plain = name.encode()
            wide = name.encode("utf-16-le")
            if plain in lowered or wide in lowered:
                problems.append(f"{path}: contains the name '{name}'")
        for name in DENY_LONG_MARKS:
            if name.encode() in lowered or name.encode("utf-16-le") in lowered:
                problems.append(f"{path}: contains the name '{name}'")
        for run in re.findall(rb"[\x20-\x7e]{6,}", lowered):
            if run.startswith(b"_z"):
                continue  # a mangled symbol name of the toolchain
            for name in DENY_SHORT_NAMES:
                if re.search(rb"(?<![a-z0-9])" + re.escape(name.encode()) + rb"(?![a-z0-9])", run):
                    problems.append(f"{path}: contains the name '{name}' in the string {run[:60]!r}")
        imports = set()
        for tool in (["nm", "-D", "--undefined-only", path], ["nm", "--undefined-only", path]):
            try:
                out = subprocess.run(tool, capture_output=True, text=True).stdout
            except FileNotFoundError:
                out = ""
            for line in out.splitlines():
                fields = line.split()
                if fields:
                    imports.add(fields[-1].split("@")[0])
        for name in sorted(imports & NETWORK_IMPORTS):
            problems.append(f"{path}: imports the network function '{name}'")
    for problem in problems:
        print(problem)
    print(f"binary scan: {len(problems)} problem(s)")
    return 1 if problems else 0


def main():
    if len(sys.argv) >= 2 and sys.argv[1] == "source":
        return scan_source(sys.argv[2] if len(sys.argv) > 2 else os.getcwd())
    if len(sys.argv) >= 3 and sys.argv[1] == "binary":
        args = sys.argv[2:]
        folders = []
        while len(args) >= 2 and args[0] == "--text":
            folders.append(args[1])
            args = args[2:]
        return scan_binary(args, folders) if args else 2
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main())
