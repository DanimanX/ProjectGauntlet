# FireHearth — Sega Saturn (SH-2) Ghidra bootstrap.
# @category FireHearth
# @runtime PyGhidra
#
# Runs as a -preScript right after the BinaryLoader import, before
# auto-analysis:
#   * marks the imported block as the program image (RX at the load address)
#   * creates the Saturn memory blocks from config/saturn_map.json
#   * labels the peripheral register bases
#   * creates functions from config/symbols.txt when it is seeded
# Idempotent: existing blocks/labels are left as they are.

import json
import os

from ghidra.program.model.symbol import SourceType
from ghidra.program.model.data import ByteDataType, WordDataType, DWordDataType

prog = currentProgram  # noqa: F821 (provided by GhidraScript)
args = getScriptArgs()  # noqa: F821
root = os.environ.get("FIREHEARTH_ROOT", os.getcwd())
map_path = args[0] if args and not args[0].startswith("-") else os.path.join(
    root, "config/saturn_map.json")
symbol_path = os.environ.get(
    "FIREHEARTH_SEED_SYMBOLS", os.path.join(root, "config/symbols.txt"))

mem = prog.getMemory()
st = prog.getSymbolTable()
fm = prog.getFunctionManager()
listing = prog.getListing()
space = prog.getAddressFactory().getDefaultAddressSpace()


def A(x):
    return space.getAddress(x)


with open(map_path) as f:
    cfg = json.load(f)

base = int(cfg.get("base", "0x06004000"), 16)
IMG_NAME = "PROGRAM_IMAGE"

# ---------------------------------------------------------------- image block
img_res = mem.getBlock(A(base))
if img_res is not None:
    try:
        img_res.setName(IMG_NAME)
        img_res.setRead(True)
        img_res.setWrite(False)
        img_res.setExecute(True)
        print("image block: %s 0x%08X-0x%08X" % (IMG_NAME, img_res.getStart().getOffset(),
                                                 img_res.getEnd().getOffset()))
    except Exception as exc:  # noqa: BLE001 - Ghidra throws many types
        print("warn: could not rename image block: %s" % exc)
else:
    print("warn: no memory block at 0x%08X after import" % base)


# ------------------------------------------------------------- entry function
def make_function(addr, name):
    """Create (or rename) a function, tolerating an existing one."""
    try:
        a = A(addr)
        fn = fm.getFunctionAt(a)
        if fn is not None:
            return fn
        listing.clearCodeUnits(a, a, False)
        disassemble(a)  # noqa: F821
        fn = fm.getFunctionAt(a)
        if fn is None:
            fn = createFunction(a, name)  # noqa: F821
        return fn
    except Exception as exc:  # noqa: BLE001
        print("warn: could not create function %s at 0x%08X: %s" % (name, addr, exc))
        return None


# The BinaryLoader import does not seed an entry point, so SH-2 analysis
# would start from nothing and find no functions at all. Seed the load
# address (plus any explicit entries in the map config) and let
# auto-analysis follow the calls and literal pools from there.
entries = cfg.get("entries") or [cfg.get("base", "0x06004000")]
for i, entry in enumerate(entries):
    addr = int(entry, 16)
    fn = make_function(addr, "_start" if i == 0 else "entry_%08X" % addr)
    if fn is not None:
        print("entry function: %s at 0x%08X" % (fn.getName(), addr))


def overlaps(start, end):
    b = mem.getBlock(A(start))
    return b is not None or mem.getBlock(A(end)) is not None


# ------------------------------------------------------------- saturn blocks
created = 0
skipped = 0
for blk in cfg.get("blocks", []):
    start = int(blk["start"], 16)
    size = int(blk["size"], 16)
    end = start + size - 1
    name = blk["name"]
    if start <= base <= end or overlaps(start, end):
        # Never carve into the imported image; annotate instead.
        skipped += 1
        print("skip block %-18s 0x%08X-0x%08X (overlaps program image)"
              % (name, start, end))
        continue
    if mem.getBlock(A(start)) is not None and mem.getBlock(A(start)).getName() == name:
        skipped += 1
        continue
    try:
        block = mem.createUninitializedBlock(name, A(start), size, False)
        block.setRead(bool(blk.get("read", True)))
        block.setWrite(bool(blk.get("write", True)))
        block.setExecute(False)
        block.setVolatile(bool(blk.get("volatile", False)))
        if blk.get("comment"):
            block.setComment(blk["comment"])
        created += 1
    except Exception as exc:  # noqa: BLE001
        skipped += 1
        print("warn: block %s at 0x%08X failed: %s" % (name, start, exc))

print("saturn blocks: %d created, %d skipped" % (created, skipped))

# -------------------------------------------------------------- register labels
COUNT_W = WordDataType()
COUNT_D = DWordDataType()
for blk in cfg.get("blocks", []):
    name = blk["name"]
    start = int(blk["start"], 16)
    size = int(blk["size"], 16)
    if size > 0x1000:
        continue          # RAM/ROM blocks are not register windows
    if name in ("BIOS_ROM", "HIGH_WORK_RAM", "LOW_WORK_RAM"):
        continue
    try:
        st.createLabel(A(start), "REG_%s" % name, SourceType.USER_DEFINED).setPrimary()
        # 32-bit buses get dwords, 16-bit peripherals (VDP1/VDP2/SMPC/CD) words
        if "VDP" in name or name in ("SMPC", "CD_BLOCK"):
            listing.createData(A(start), COUNT_W)
        else:
            listing.createData(A(start), COUNT_D)
    except Exception as exc:  # noqa: BLE001
        print("warn: label %s: %s" % (name, exc))

# ------------------------------------------------------------ seeded symbols
def import_symbols(path):
    if not os.path.exists(path):
        return 0
    n = 0
    with open(path) as f:
        for line in f:
            line = line.split("#", 1)[0].strip()
            if not line:
                continue
            parts = line.replace(",", " ").split()
            if len(parts) < 3:
                continue
            try:
                addr = int(parts[0], 16)
            except ValueError:
                continue
            kind, name = parts[1].lower(), parts[2]
            if not kind.startswith("f"):
                continue
            try:
                a = A(addr)
                fn = fm.getFunctionAt(a)
                if fn is None:
                    fn = make_function(addr, name)
                if fn is not None:
                    fn.setName(name, SourceType.USER_DEFINED)
                    n += 1
            except Exception as exc:  # noqa: BLE001
                print("warn: symbol %s at 0x%08X: %s" % (name, addr, exc))
    return n


seeded = import_symbols(symbol_path)
print("seeded functions from symbols.txt: %d" % seeded)

# ------------------------------------------------------------ summary report
print("--- FireHearth setup summary ---")
print("image      : 0x%08X" % base)
print("language   : %s" % prog.getLanguage().getLanguageID())
for block in mem.getBlocks():
    print("  %-18s 0x%08X-0x%08X %s%s%s" % (
        block.getName(), block.getStart().getOffset(), block.getEnd().getOffset(),
        "R" if block.isRead() else "-",
        "W" if block.isWrite() else "-",
        "X" if block.isExecute() else "-"))
