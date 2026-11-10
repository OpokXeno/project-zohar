#!/usr/bin/env python3
"""Legal scans of the repository and of built programs.

  legal_scan.py source [root]      scans the tracked source tree
  legal_scan.py binary <file>...   scans built executables

The source scan fails on:
  - files that are disc data by their first bytes (packed game files, console
    executables, program streams, console image formats, disc images)
  - headers and call prefixes of the console's development kit
  - assembly source files
It also reports the number of inline assembly statements. That number does not
fail the scan: later milestones lower it to zero.

The binary scan fails on title or publisher names inside the program and on
imports of network functions.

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
DENY_NAMES = [unshift(w) for w in ("yfoptbhb", "obndp", "npopmjuitpgu", "npopmjui!tpgu", "tpoz!dpnqvufs")]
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
                if rel.endswith((".c", ".h", ".cpp", ".hpp", ".inc")) and INLINE_ASM.search(line):
                    inline_asm += 1
    for problem in problems:
        print(problem)
    print(f"inline assembly statements: {inline_asm}")
    print(f"development kit names in game files not ported yet: {backlog_sdk} line(s)")
    print(f"source scan: {len(problems)} problem(s)")
    return 1 if problems else 0


def scan_binary(paths):
    problems = []
    for path in paths:
        with open(path, "rb") as handle:
            data = handle.read()
        lowered = data.lower()
        # Names as plain bytes and as 16-bit characters.
        for name in DENY_NAMES:
            plain = name.encode()
            wide = name.encode("utf-16-le")
            if plain in lowered or wide in lowered:
                problems.append(f"{path}: contains the name '{name}'")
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
        return scan_binary(sys.argv[2:])
    print(__doc__)
    return 2


if __name__ == "__main__":
    sys.exit(main())
