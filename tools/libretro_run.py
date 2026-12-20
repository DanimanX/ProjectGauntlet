#!/usr/bin/env python3
"""Run a Saturn disc headless in a libretro core with scripted joypad input.

Ymir is interactive only and MAME needs a Saturn CD-block ROM set this repo
does not ship, so this drives the Yabause libretro core directly through
ctypes: no window, no audio device, exact frame control.

It presses buttons on chosen frames, saves PPM screenshots, and can dump
Saturn high work RAM (0x06000000..0x060FFFFF, decoded from a savestate) to
compare game variables against the retail disc.

Usage:
  python3 tools/libretro_run.py --disc work/patched_disc/firehearth.cue \\
      --frames 3800 --press 3000-3010:START --out work/lr_patched
  python3 tools/libretro_run.py --disc "baserom/.../Magic Knight Rayearth (USA).cue" \\
      --frames 3025 --press 3000-3010:START --hwram 2995,3003 --out work/lr_retail

Buttons: B Y SELECT START UP DOWN LEFT RIGHT A X L R (libretro joypad names;
Yabause maps them to the Saturn pad).  Reference values (2026-12-12): in the
retail disc the pad words at 0x060A13DA/0x060A13E6 read 0xFFFF idle and
0xF7FF while START is held, and START at frame 3000 skips the second attract
FMV to the "Press Start Button" screen.
"""

from __future__ import annotations

import argparse
import ctypes as C
import os
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
DEFAULT_CORE = "/usr/lib/libretro/yabause_libretro.so"
DEFAULT_SYSDIR = os.path.expanduser("~/.config/retroarch/system")
DEFAULT_RETAIL_BIN = os.path.join(ROOT, "baserom", "usa", "1ST_READ.BIN")

BUTTONS = dict(B=0, Y=1, SELECT=2, START=3, UP=4, DOWN=5, LEFT=6, RIGHT=7,
               A=8, X=9, L=10, R=11)

# libretro environment commands used here
ENV_GET_CAN_DUPE = 3
ENV_GET_SYSTEM_DIRECTORY = 9
ENV_SET_PIXEL_FORMAT = 10
ENV_GET_LOG_INTERFACE = 27
ENV_GET_PERF_INTERFACE = 28
ENV_GET_SAVE_DIRECTORY = 31

ENV_FN = C.CFUNCTYPE(C.c_bool, C.c_uint, C.c_void_p)
VIDEO_FN = C.CFUNCTYPE(None, C.c_void_p, C.c_uint, C.c_uint, C.c_size_t)
AUDIO_FN = C.CFUNCTYPE(None, C.c_int16, C.c_int16)
AUDIO_BATCH_FN = C.CFUNCTYPE(C.c_size_t, C.c_void_p, C.c_size_t)
POLL_FN = C.CFUNCTYPE(None)
INPUT_FN = C.CFUNCTYPE(C.c_int16, C.c_uint, C.c_uint, C.c_uint, C.c_uint)
LOG_FN = C.CFUNCTYPE(None, C.c_int, C.c_char_p)  # variadic tail ignored
TIME_FN = C.CFUNCTYPE(C.c_int64)
U64_FN = C.CFUNCTYPE(C.c_uint64)
PTR_FN = C.CFUNCTYPE(None, C.c_void_p)
VOID_FN = C.CFUNCTYPE(None)


class PerfInterface(C.Structure):
    _fields_ = [("get_time_usec", TIME_FN), ("get_cpu_features", U64_FN),
                ("get_perf_counter", TIME_FN), ("perf_register", PTR_FN),
                ("perf_start", PTR_FN), ("perf_stop", PTR_FN), ("perf_log", VOID_FN)]


class GameInfo(C.Structure):
    _fields_ = [("path", C.c_char_p), ("data", C.c_void_p),
                ("size", C.c_size_t), ("meta", C.c_char_p)]


def parse_presses(items: list[str]) -> list[tuple[int, int, int]]:
    """'3000-3010:START' -> (3000, 3010, 3); frames are inclusive."""
    out = []
    for item in items:
        for part in filter(None, item.split(",")):
            rng, name = part.split(":")
            lo, _, hi = rng.partition("-")
            out.append((int(lo), int(hi or lo), BUTTONS[name.upper()]))
    return out


def parse_frames(text: str) -> set[int]:
    return {int(x) for x in text.split(",") if x}


def frame_to_ppm(raw: bytes, w: int, h: int, pitch: int, fmt: int) -> bytes:
    out = bytearray(w * h * 3)
    o = 0
    for y in range(h):
        row = raw[y * pitch:(y + 1) * pitch]
        for x in range(w):
            if fmt == 1:  # XRGB8888
                b, g, r = row[4 * x], row[4 * x + 1], row[4 * x + 2]
            else:
                v = row[2 * x] | row[2 * x + 1] << 8
                if fmt == 2:  # RGB565
                    r, g, b = (v >> 11) << 3, ((v >> 5) & 63) << 2, (v & 31) << 3
                else:  # 0RGB1555
                    r, g, b = ((v >> 10) & 31) << 3, ((v >> 5) & 31) << 3, (v & 31) << 3
            out[o:o + 3] = bytes((r, g, b))
            o += 3
    return b"P6 %d %d 255\n" % (w, h) + bytes(out)


def swap16(data: bytes) -> bytes:
    b = bytearray(data)
    b[0::2], b[1::2] = data[1::2], data[0::2]
    return bytes(b)


def find_hwram(state: bytes, retail_bin: str) -> int:
    """Offset of 0x06000000 inside a Yabause savestate.

    Yabause stores high work RAM byte-swapped per 16-bit word.  It is located
    through a slice of the retail .rodata (0x06056800..), which the rebuilt
    binary keeps byte-identical, so the same search works for both discs.
    """
    with open(retail_bin, "rb") as f:
        rom = f.read()
    sig = rom[0x06057000 - 0x06004000:0x06057000 - 0x06004000 + 64]
    hit = state.find(swap16(sig))
    if hit < 0:
        raise RuntimeError("high work RAM not found in savestate")
    return hit - 0x57000


def main(argv: list[str] | None = None) -> int:
    p = argparse.ArgumentParser(description=__doc__,
                                formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--disc", required=True, help="Saturn .cue")
    p.add_argument("--frames", type=int, required=True)
    p.add_argument("--out", required=True, help="output directory")
    p.add_argument("--press", action="append", default=[],
                   help="FROM-TO:BUTTON[,...] (repeatable)")
    p.add_argument("--snap", default="", help="extra screenshot frames, comma list")
    p.add_argument("--snap-every", type=int, default=100,
                   help="screenshot period in frames (0 = off)")
    p.add_argument("--hwram", default="", help="frames to dump high work RAM, comma list")
    p.add_argument("--core", default=DEFAULT_CORE)
    p.add_argument("--sysdir", default=DEFAULT_SYSDIR, help="directory with saturn_bios.bin")
    p.add_argument("--retail-bin", default=DEFAULT_RETAIL_BIN)
    p.add_argument("--state", default="", help="frames to save the raw core savestate (state%%05d.bin), comma list")
    p.add_argument("--wav", default="", help="write the core's audio (16-bit stereo, 44.1 kHz) to this WAV")
    args = p.parse_args(argv)

    os.makedirs(args.out, exist_ok=True)
    presses = parse_presses(args.press)
    snaps = parse_frames(args.snap)
    dumps = parse_frames(args.hwram)
    st = {"frame": 0, "fmt": 0}

    core = C.CDLL(args.core)
    sysdir = C.create_string_buffer(os.path.abspath(args.sysdir).encode())
    savedir = C.create_string_buffer(os.path.abspath(args.out).encode())

    @LOG_FN
    def log_cb(level, fmt):
        pass

    @TIME_FN
    def usec():
        return int(time.monotonic() * 1e6)

    @U64_FN
    def zero():
        return 0

    @PTR_FN
    def nop_ptr(_):
        pass

    @VOID_FN
    def nop():
        pass

    perf = PerfInterface(usec, zero, usec, nop_ptr, nop_ptr, nop_ptr, nop)

    @ENV_FN
    def env(cmd, data):
        cmd &= 0xFFFF
        if cmd in (ENV_GET_SYSTEM_DIRECTORY, ENV_GET_SAVE_DIRECTORY):
            buf = sysdir if cmd == ENV_GET_SYSTEM_DIRECTORY else savedir
            C.cast(data, C.POINTER(C.c_void_p))[0] = C.addressof(buf)
            return True
        if cmd == ENV_SET_PIXEL_FORMAT:
            st["fmt"] = C.cast(data, C.POINTER(C.c_int))[0]
            return True
        # Yabause calls these without checking, so they must be provided.
        if cmd == ENV_GET_LOG_INTERFACE:
            C.cast(data, C.POINTER(C.c_void_p))[0] = C.cast(log_cb, C.c_void_p).value
            return True
        if cmd == ENV_GET_PERF_INTERFACE:
            C.memmove(data, C.byref(perf), C.sizeof(perf))
            return True
        if cmd == ENV_GET_CAN_DUPE:
            C.cast(data, C.POINTER(C.c_bool))[0] = True
            return True
        return False

    @VIDEO_FN
    def video(buf, w, h, pitch):
        f = st["frame"]
        if buf and ((args.snap_every and f % args.snap_every == 0) or f in snaps):
            raw = C.string_at(buf, pitch * h)
            with open(os.path.join(args.out, "f%05d.ppm" % f), "wb") as fh:
                fh.write(frame_to_ppm(raw, w, h, pitch, st["fmt"]))

    @AUDIO_FN
    def audio(_l, _r):
        pass

    pcm = bytearray()

    @AUDIO_BATCH_FN
    def audio_batch(data, n):
        if args.wav and data:
            pcm.extend(C.string_at(data, n * 4))  # n stereo frames of int16
        return n

    @INPUT_FN
    def input_state(port, device, _index, button):
        if port != 0 or device != 1:  # RETRO_DEVICE_JOYPAD on port 1
            return 0
        f = st["frame"]
        return int(any(lo <= f <= hi and b == button for lo, hi, b in presses))

    core.retro_set_environment(env)
    core.retro_init()
    core.retro_set_video_refresh(video)
    core.retro_set_audio_sample(audio)
    core.retro_set_audio_sample_batch(audio_batch)
    core.retro_set_input_poll(nop)
    core.retro_set_input_state(input_state)

    game = GameInfo(os.path.abspath(args.disc).encode(), None, 0, None)
    if not core.retro_load_game(C.byref(game)):
        print("error: core refused the disc", file=sys.stderr)
        return 1
    core.retro_set_controller_port_device(0, 1)
    core.retro_serialize_size.restype = C.c_size_t
    core.retro_serialize.restype = C.c_bool

    hw_off = None
    for i in range(args.frames):
        st["frame"] = i
        core.retro_run()
        if args.state and i in [int(x) for x in args.state.split(",") if x]:
            n = core.retro_serialize_size()
            buf = C.create_string_buffer(n)
            if core.retro_serialize(buf, C.c_size_t(n)):
                with open(os.path.join(args.out, "state%05d.bin" % i), "wb") as fh:
                    fh.write(buf.raw)
        if i in dumps:
            n = core.retro_serialize_size()
            buf = C.create_string_buffer(n)
            if not core.retro_serialize(buf, C.c_size_t(n)):
                print(f"warning: savestate failed at frame {i}", file=sys.stderr)
                continue
            if hw_off is None:
                hw_off = find_hwram(buf.raw, args.retail_bin)
            ram = swap16(buf.raw[hw_off:hw_off + 0x100000])
            with open(os.path.join(args.out, "hwram%05d.bin" % i), "wb") as fh:
                fh.write(ram)

    core.retro_unload_game()
    core.retro_deinit()
    if args.wav:
        import wave
        with wave.open(args.wav, "wb") as w:
            w.setnchannels(2)
            w.setsampwidth(2)
            w.setframerate(44100)
            w.writeframes(bytes(pcm))
    print(f"ran {args.frames} frames, pixel format {st['fmt']}, output in {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
