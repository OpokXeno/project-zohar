#!/usr/bin/env python3
"""Lists the game files that compile for the host and carry no trace of the console's
hardware or kit, and adds them to games/<game>/PORT_STATUS.txt (with --add).

A file passes when BACKLOG.txt shows no error for it and neither it nor its own header
names a kit or kernel function, a hardware address, inline assembly or packet building.
Run backlog.py first.
"""
import collections
import os
import re
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from port_game import GAME, LABEL, REPO, ROOT  # noqa: E402

CHECKS = [
    ("kit name", re.compile(r"\b(sce|Sce|SCE_)[A-Z_]\w*")),
    ("kernel call", re.compile(
        r"\b(CreateThread|StartThread|WakeupThread|SleepThread|WaitSema|SignalSema|CreateSema|DeleteSema|GetThreadId"
        r"|ChangeThreadPriority|RotateThreadReadyQueue|AddIntcHandler|EnableIntc|DisableIntc|AddDmacHandler|EnableDmac"
        r"|DisableDmac|FlushCache|iFlushCache|SetAlarm|ExitThread|TerminateThread|iSignalSema|iWakeupThread"
        r"|ReferThreadStatus|SetGsCrt|GsGetIMR|GsPutIMR|ResetEE|EIntr|DIntr|ExitDeleteThread|SifInitRpc|SifCallRpc"
        r"|SifBindRpc|SifLoadModule|AllocSysMemory|FreeSysMemory|QueryMaxFreeMemSize|CpuDisableIntr|CpuEnableIntr"
        r"|CpuSuspendIntr|CpuResumeIntr|RegisterLibraryEntries|DelayThread|iWakeupThread)\b")),
    ("middleware call", re.compile(r"\b(korgEvag\w*|ADX[TFMB]_\w+|ADXPS2_\w+|mwPly\w+|mwSfd\w+|MWSFD\w+|sndf[A-Z_]\w*|SNDF_\w+|soundIop\w+|inflate\w*|png_\w+)")),
    ("hardware address", re.compile(r"\b0x(1000|1200|7000|1100|B000|b000|1F80|1f80|BF80|bf80)[0-9A-Fa-f]{4}\b")),
    ("inline assembly", re.compile(r"__asm__")),
    # The kit's register macros are caught by the "kit name" check above.
    ("packet building", re.compile(r"\b(GIF|VIF|DMA|GS_SET|giftag|GifTag|x1_xglPacket|UNPACK|qword|QWORD)\w*")),
]


def main():
    clean = []
    with open(os.path.join(ROOT, "BACKLOG.txt"), encoding="utf-8") as handle:
        for line in handle:
            match = re.match(r"\s+(src/\S+\.c)\s+((?:\s*\d+)+)\s*$", line)
            if match and all(int(x) == 0 for x in match.group(2).split()):
                clean.append(match.group(1))
    with open(os.path.join(ROOT, "PORT_STATUS.txt"), encoding="utf-8") as handle:
        listed = {line.strip() for line in handle}
    passed, reasons = [], collections.Counter()
    for rel in clean:
        text = ""
        for path in (rel, rel[:-2] + ".h"):
            full = os.path.join(ROOT, path)
            if os.path.exists(full):
                with open(full, encoding="utf-8", errors="replace") as handle:
                    text += handle.read()
        text = re.sub(r"/\*.*?\*/|//[^\n]*", "", text, flags=re.S)
        found = [name for name, pattern in CHECKS if pattern.search(text)]
        for name in found:
            reasons[name] += 1
        if not found:
            passed.append(rel)
    new = []
    for rel in passed:
        for path in (rel, rel[:-2] + ".h"):
            if path not in listed and os.path.exists(os.path.join(ROOT, path)):
                new.append(path)
    print(f"{len(clean)} files compile, {len(passed)} of them without a trace of hardware or kit: {dict(reasons)}")
    print(f"{len([p for p in new if p.endswith('.c')])} source files are not in the build yet")
    if "--add" in sys.argv and new:
        with open(os.path.join(ROOT, "PORT_STATUS.txt"), "a", encoding="utf-8") as handle:
            handle.write("\n".join(new) + "\n")
        print(f"added {len(new)} paths")


if __name__ == "__main__":
    main()
