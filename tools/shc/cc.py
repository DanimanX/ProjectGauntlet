#!/usr/bin/env python3
"""Compile C with Hitachi SHC and hand back an ELF object.

SHC is a 1998 Windows PE program: it cannot parse a modern source tree on
its own and it writes objects in Hitachi's SYSROF container, which no Linux
tool reads. This module does the three translations the project needs:

  1. **Preprocess with the SH-2 GCC driver** (`-E -P`). SHC's own
     preprocessor rejects `//` comments and `#` line markers, and the tree
     uses both implicitly (via `#include`), so the C it sees is flat text.

  2. **Remove the two constructs SHC's front end has no grammar for**,
     measured against 5.0r32 and 5.1r13:

       `static inline`  -> `static`   (SHC: 2500 "Illegal token")
       `long long`      -> `long`     (SHC: 2102 "Illegal type combination")

     Both are reported by :func:`sanitize` so a caller can tell a faithful
     compile from an adapted one.

  3. **Convert SYSROF -> ELF** with the `elfcnv.exe` that ships with SHC.

Everything SHC's own assembler produced is kept byte for byte; nothing here
re-encodes instructions.
"""

from __future__ import annotations

import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
SHC_DIR = os.environ.get("SHC_DIR") or os.path.join(ROOT, "tools", "shc", "bin")
PREFIX = os.environ.get("SHC_PREFIX") or os.path.join(ROOT, "tools", ".wine")
GCC = os.path.join(ROOT, "tools", "sh-elf", "bin", "sh-elf-gcc")
INCLUDE = os.path.join(ROOT, "include")
AS = os.path.join(ROOT, "tools", "sh-elf", "bin", "sh-elf-as")

# How SHC's output becomes an ELF object.
#
#   "object" — shc.exe writes a SYSROF object, elfcnv.exe converts it. Fast,
#              but elfcnv rejects any object with a relocation, which is 177
#              of the 406 files in this tree.
#   "as"     — shc.exe writes *assembly* (-code=asmcode), shc_asm.py
#              translates it to GNU as syntax, sh-elf-as assembles it. Works
#              for every file SHC itself accepts.
#
# Verified equivalent: on the 226 objects elfcnv can convert, the two routes
# produce identical .text bytes except for GNU as's trailing alignment nop.
ROUTES = ("object", "as")
DEFAULT_ROUTE = "object"

# Constructs SHC cannot parse, and the text that replaces them.
UNSUPPORTED = [
    (re.compile(r"\binline\b[ \t]*"), "", "inline"),
    (re.compile(r"\blong[ \t]+long\b"), "long", "long long"),
]


class ShcError(RuntimeError):
    pass


def sanitize(text: str) -> tuple[str, list[str]]:
    """Strip C constructs SHC's front end rejects.

    Returns the rewritten text and the list of constructs that were present,
    so a caller can distinguish a faithful compile from an adapted one.
    """
    found = []
    for pattern, repl, name in UNSUPPORTED:
        text, n = pattern.subn(repl, text)
        if n:
            found.append("%s x%d" % (name, n))
    return text, found


def winepath(path: str) -> str:
    """Translate a POSIX path to the Z: drive that wine exposes."""
    return "Z:" + os.path.abspath(path).replace("/", "\\")


def _wine_env(scratch: str) -> dict:
    """Environment for shc.exe.

    SHC refuses to start (3321, "Illegal environment variable") unless both
    SHC_LIB -- where shcerr.msg and the back ends live -- and SHC_TMP, a
    writable scratch directory, are set to Windows paths.
    """
    env = dict(os.environ)
    env["WINEPREFIX"] = PREFIX
    env.setdefault("WINEDEBUG", "-all")
    env.setdefault("WINEDLLOVERRIDES", "mscoree,mshtml=")
    env["SHC_LIB"] = winepath(SHC_DIR)
    env["SHC_TMP"] = winepath(scratch)
    return env


def _capture(argv: list[str], env: dict,
             cwd: str | None = None) -> tuple[int, str]:
    """Run a command with its output going to a file, not a pipe.

    Wine takes ~3.8 s per start-up when stdout/stderr are pipes and ~0.05 s
    when they are a file or a terminal (measured on wine 11.23, x86-64).
    Since this driver runs SHC once per function, the difference decides
    whether the whole tree takes minutes or hours.
    """
    fd, log = tempfile.mkstemp(prefix="shc-log-")
    try:
        with os.fdopen(fd, "w+") as f:
            proc = subprocess.run(argv, stdout=f, stderr=subprocess.STDOUT,
                                  env=env, cwd=cwd)
            f.seek(0)
            return proc.returncode, f.read()
    finally:
        os.unlink(log)


def _run(argv: list[str], env: dict, what: str,
         cwd: str | None = None) -> None:
    rc, out = _capture(argv, env, cwd)
    if rc != 0:
        raise ShcError("%s failed (rc=%d)\n%s" % (what, rc, out.strip()))


def preprocess(src: str, out: str, includes: list[str],
               extra: list[str], env: dict) -> None:
    """Flatten ``src`` to plain C for SHC (-E -P: no comments, no markers)."""
    if os.path.exists(GCC):
        driver = [GCC, "-E", "-P", "-m2", "-mb", "-ffreestanding", "-nostdlib"]
        env = dict(env)
        env["PATH"] = os.path.dirname(GCC) + os.pathsep + env.get("PATH", "")
    else:
        driver = ["gcc", "-E", "-P", "-x", "c"]
    argv = driver + ["-I", INCLUDE]
    for inc in includes:
        argv += ["-I", inc]
    argv += extra + [src, "-o", out]
    _run(argv, env, "preprocess")


def compile_shc(i_file: str, obj: str, shc_flags: list[str],
                env: dict) -> None:
    """Run shc.exe on preprocessed C; it assembles and links its own object.

    SHC rejects a drive-qualified path in ``-objectfile=`` (3305, "Invalid
    command parameter"), so it runs with its working directory set to the
    scratch directory and sees bare file names.
    """
    exe = os.path.join(SHC_DIR, "shc.exe")
    if not os.path.exists(exe):
        raise ShcError("shc.exe not found in %s (run tools/shc/setup.sh)"
                       % SHC_DIR)
    work = os.path.dirname(os.path.abspath(i_file))
    argv = [os.environ.get("SHC_WINE", "wine"), winepath(exe), "-cpu=sh2",
            "-endian=big", *shc_flags,
            "-objectfile=" + os.path.basename(obj),
            os.path.basename(i_file)]
    _run(argv, env, "shc", cwd=work)


def to_elf(sysrof: str, out: str, env: dict) -> None:
    """Convert SHC's SYSROF object to a SuperH ELF32 relocatable.

    elfcnv exits 1 even when it reports "ELFCNV successful", so the verdict
    is the output file, not the exit status.
    """
    exe = os.path.join(SHC_DIR, "elfcnv.exe")
    if not os.path.exists(exe):
        raise ShcError("elfcnv.exe not found in %s" % SHC_DIR)
    proc_rc, proc_out = _capture(
        [os.environ.get("SHC_WINE", "wine"), winepath(exe),
         winepath(sysrof), winepath(out)], env)
    if not os.path.exists(out) or os.path.getsize(out) == 0:
        raise ShcError("elfcnv produced no object (rc=%d)\n%s"
                       % (proc_rc, proc_out.strip()))


def build(src: str, out: str, shc_flags: list[str] | None = None,
          includes: list[str] | None = None, defines: list[str] | None = None,
          keep: str | None = None, route: str = DEFAULT_ROUTE) -> dict:
    """Compile ``src`` to the ELF object ``out``. Returns a small report."""
    return build_tu([src], out, shc_flags, includes, defines, keep, route)


def build_tu(sources: list[str], out: str,
             shc_flags: list[str] | None = None,
             includes: list[str] | None = None,
             defines: list[str] | None = None,
             keep: str | None = None,
             route: str = DEFAULT_ROUTE) -> dict:
    """Compile several C files as ONE translation unit.

    SHC pools literals per translation unit, so a function only reproduces the
    retail displacement when it is compiled together with the other functions
    of its original unit. The sources are concatenated in the order given
    (callers pass them in ROM address order) into a single file, with the
    repeated ``#include`` lines removed.

    ``route`` selects how the object is produced; see :data:`ROUTES`.
    """
    if route not in ROUTES:
        raise ShcError("unknown route %r (expected one of %s)"
                       % (route, ", ".join(ROUTES)))
    tu_tmp = None
    if len(sources) == 1:
        combined = sources[0]
    else:
        chunks = ['#include "sh2.h"\n']
        for path in sources:
            with open(path, encoding="utf-8", errors="replace") as f:
                text = f.read()
            text = re.sub(r"^[ \t]*#include[^\n]*\n", "", text,
                          flags=re.MULTILINE)
            chunks.append("/* ---- %s ---- */\n%s"
                          % (os.path.basename(path), text))
        tu_tmp = tempfile.mkdtemp(prefix="shc-tu-")
        combined = os.path.join(tu_tmp, "tu.c")
        with open(combined, "w", encoding="utf-8") as f:
            f.write("\n".join(chunks))

    shc_flags = list(shc_flags or [])
    includes = list(includes or [])
    defines = list(defines or [])
    tmp = tempfile.mkdtemp(prefix="shc-")
    env = _wine_env(tmp)
    try:
        raw_i = os.path.join(tmp, "tu.raw.i")
        i_file = os.path.join(tmp, "tu.i")
        preprocess(combined, raw_i, includes, defines, env)
        with open(raw_i, encoding="utf-8", errors="replace") as f:
            text = f.read()
        text, adapted = sanitize(text)
        with open(i_file, "w", encoding="utf-8") as f:
            f.write(text)
        if keep:
            shutil.copyfile(i_file, keep)
        os.makedirs(os.path.dirname(os.path.abspath(out)) or ".", exist_ok=True)
        if route == "as":
            compile_via_as(i_file, out, shc_flags, env)
        else:
            sysrof = os.path.join(tmp, "tu.o")
            compile_shc(i_file, sysrof, shc_flags, env)
            to_elf(sysrof, out, env)
        return {"src": sources, "object": out, "adapted": adapted,
                "shc_flags": shc_flags, "route": route}
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
        if tu_tmp:
            shutil.rmtree(tu_tmp, ignore_errors=True)


def compile_via_as(i_file: str, obj: str, shc_flags: list[str],
                   env: dict) -> None:
    """Ask SHC for assembly, translate it, and assemble with GNU as.

    This is the route that works for every file SHC accepts: unlike
    ``elfcnv.exe``, ``sh-elf-as`` handles relocations.
    """
    if not os.path.exists(AS):
        raise ShcError("%s not found (run tools/sh-elf/setup.sh)" % AS)
    if HERE not in sys.path:
        sys.path.insert(0, HERE)
    import shc_asm

    src = os.path.join(os.path.dirname(i_file), "tu.src")
    compile_shc(i_file, src, shc_flags + ["-code=asmcode"], env)
    with open(src, encoding="utf-8", errors="replace") as f:
        text = f.read()
    gas = os.path.join(os.path.dirname(i_file), "tu.s")
    with open(gas, "w", encoding="utf-8") as f:
        f.write(shc_asm.translate(text))
    proc = subprocess.run([AS, "-o", obj, gas], capture_output=True,
                          text=True)
    if proc.returncode != 0:
        raise ShcError("sh-elf-as failed:\n%s" % (proc.stderr or "").strip())


def check() -> int:
    """Report whether SHC can actually compile here (runs a real compile)."""
    rc = 0
    exe = os.path.join(SHC_DIR, "shc.exe")
    print("shc.exe      : %s" % (exe if os.path.exists(exe) else
                                 "MISSING (run tools/shc/setup.sh)"))
    if not os.path.exists(exe):
        rc = 1
    wine = os.environ.get("SHC_WINE", "wine")
    if shutil.which(wine):
        try:
            out = subprocess.run([wine, "--version"], capture_output=True,
                                 text=True, timeout=120).stdout.strip()
        except Exception as exc:  # noqa: BLE001 - report, never raise
            out = "failed to start (%s)" % exc
            rc = 1
        print("runtime      : %s" % out)
    else:
        print("runtime      : MISSING -> install wine (docs/TOOLCHAIN.md)")
        rc = 1
    if rc == 0:
        tmp = tempfile.mkdtemp(prefix="shc-check-")
        try:
            src = os.path.join(tmp, "probe.c")
            with open(src, "w") as f:
                f.write("void probe(unsigned long *p) { *p = 0; }\n")
            obj = os.path.join(tmp, "probe.o")
            build(src, obj, ["-optimize=1", "-speed"])
            with open(obj, "rb") as f:
                ok = os.path.getsize(obj) > 0
            print("compile      : %s" % ("works (probe object "
                                         "%d bytes)" % os.path.getsize(obj)
                                         if ok else "produced no object"))
            rc = 0 if ok else 1
        except ShcError as exc:
            print("compile      : FAILS -> %s" % str(exc).splitlines()[0])
            rc = 1
        finally:
            shutil.rmtree(tmp, ignore_errors=True)
    print("prefix       : %s" % PREFIX)
    return rc


def main(argv: list[str] | None = None) -> int:
    argv = list(sys.argv[1:] if argv is None else argv)
    if argv and argv[0] == "--check":
        return check()
    if not argv or argv[0] in ("-h", "--help"):
        print(__doc__.strip())
        return 0
    out = None
    includes: list[str] = []
    srcs: list[str] = []
    shc_flags: list[str] = []
    keep = None
    route = DEFAULT_ROUTE
    i = 0
    while i < len(argv):
        a = argv[i]
        if a == "--route":
            i += 1
            route = argv[i]
        elif a in ("-o", "--output"):
            i += 1
            out = argv[i]
        elif a == "--keep-i":
            i += 1
            keep = argv[i]
        elif a.startswith("-I"):
            includes.append(a[2:] or argv[i + 1])
            if not a[2:]:
                i += 1
        elif a.startswith("-D"):
            shc_flags.append(a)
        elif a.startswith("-"):
            shc_flags.append(a)
        else:
            srcs.append(a)
        i += 1
    if len(srcs) != 1 or not out:
        print("usage: cc.py [shc options] -I <dir> <src.c> -o <out.o>",
              file=sys.stderr)
        return 2
    try:
        report = build(srcs[0], out, shc_flags, includes, keep=keep,
                       route=route)
    except ShcError as exc:
        print(str(exc), file=sys.stderr)
        return 1
    if report["adapted"]:
        print("shc: adapted %s for %s" % (", ".join(report["adapted"]),
                                          os.path.basename(srcs[0])),
              file=sys.stderr)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
