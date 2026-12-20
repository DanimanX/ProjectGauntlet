# FireHearth — dump Ghidra's decompiler output for every function.
# @category FireHearth
# @runtime PyGhidra
#
# Writes work/decomp/<addr>_<name>.c, one file per function: the decompiler
# pseudocode plus the address range. This is raw material for writing the
# real C in src/ — it is not itself the deliverable, and it is git-ignored
# because it derives from the game binary.

import os

from ghidra.app.decompiler import DecompInterface
from ghidra.util.task import ConsoleTaskMonitor

prog = currentProgram  # noqa: F821
args = getScriptArgs()  # noqa: F821
root = os.environ.get("FIREHEARTH_ROOT", os.getcwd())
outdir = args[0] if args else os.path.join(root, "work", "decomp")
os.makedirs(outdir, exist_ok=True)

base_addr = int(os.environ.get("FIREHEARTH_BASE", "0x06010000"), 16)
image = prog.getMemory().getBlock(
    prog.getAddressFactory().getDefaultAddressSpace().getAddress(base_addr))
lo = image.getStart().getOffset() if image else 0
hi = image.getEnd().getOffset() if image else 0xFFFFFFFF

ifc = DecompInterface()
ifc.openProgram(prog)
monitor = ConsoleTaskMonitor()

written = 0
failed = 0
fm = prog.getFunctionManager()
for fn in fm.getFunctions(True):
    entry = fn.getEntryPoint().getOffset()
    if not (lo <= entry <= hi):
        continue
    name = fn.getName()
    try:
        res = ifc.decompileFunction(fn, 60, monitor)
        if not res.decompileCompleted():
            failed += 1
            continue
        c = res.getDecompiledFunction().getC()
    except Exception as exc:  # noqa: BLE001
        failed += 1
        print("warn: %s: %s" % (name, exc))
        continue
    path = os.path.join(outdir, "%08x_%s.c" % (entry, name))
    with open(path, "w") as f:
        f.write("/* ROM 0x%08X  %s  size=0x%X */\n" % (
            entry, name, fn.getBody().getNumAddresses()))
        f.write(c)
    written += 1

print("decompiled %d functions (%d failed) -> %s" % (written, failed, outdir))
