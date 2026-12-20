# Disc and executable format

## 1. Images supported by `tools/extract_disc.py`

| Input | Geometry | User-data offset |
|---|---|---|
| `.cue` + `.bin` `MODE1/2048` | 2048 B/sector | 0 |
| `.cue` + `.bin` `MODE1/2352` | 2352 B/sector | 16 |
| `.cue` + `.bin` `MODE2/2352` | 2352 B/sector | 24 (Form 1) |
| `.iso` | 2048 B/sector | 0 |

The extractor validates the geometry by reading the *Primary Volume
Descriptor* (`CD001` at sector 16) before walking ISO9660. For a bare
`.iso`/`.bin` with no declared mode, it tries each geometry and keeps the
one that yields a valid PVD.

## 2. `IP.BIN`

- It occupies the first 16 sectors of the disc (32 KB) — the **system
  area**.
- It is **not** an ISO9660 entry: the BIOS reads it straight from the start
  of the disc, before interpreting any filesystem. That is why
  `read_system_area()` reads sectors 0..15, and why it never appears in the
  ISO listing.
- Header (measured on all three dumps; every field matches the documented
  layout except the title, see the note):

| Offset | Field | Length |
|---|---|---|
| `0x00` | `SEGA SEGASATURN` | 16 |
| `0x10` | Maker ID | 16 |
| `0x20` | Product number | 10 |
| `0x2A` | Version | 6 |
| `0x30` | Release date (`YYYYMMDD`) | 8 |
| `0x38` | Device info | 8 |
| `0x40` | Area codes | 10 |
| `0x4A` | Peripherals | 6 |
| `0x50` | Short tag (`J`, `JE`) + padding | 16 |
| `0x60` | Game title | 96 (up to `0xC0`) |

> Measured note: on these discs the title starts at `0x60`, not `0x50`. The
> 16 bytes at `0x50` hold a short tag (`J` on USA and Japan, `JE` on the
> undub) padded with spaces. The parser reports both fields.

The rest of the block holds the bootstrap that locates and loads the boot
executable. `make extract` prints the decoded fields and the SHA-256.

## 3. Boot executable

- On these discs the file is literally named **`0`** in ISO9660
  (`0;1`). Saturn has no fixed name: the loader starts whatever the disc
  asks for. The reliable convention is *the first file in the root
  directory*, and `config/versions.json` can pin the exact name per version
  (`iso_name: "0"`).
- The project stores it as `1ST_READ.BIN` (canonical name) and records the
  real name in `extract.json`.
- Loaded at **`0x06004000`**, 835 584 bytes (`0xCC000`) in all three
  versions, with no ELF header: code, literal pools, tables and data. Its
  internal structure is recovered with Ghidra plus symbols.
- Measured: the `SEGA SEGASATURN` magic does **not** appear in the first
  `0x4000` bytes, so there is no copied header and the entry is
  `0x06004000`. (Other Saturn titles do carry a `0x1000`-byte header copy
  and start at `0x06005000`; `make check` reports both cases.)
- `make check` prints the magic offsets, the version verdict and SH-2
  statistics for the first `0x2000` bytes.
- If the game uses overlays, the main binary only holds the core: extra
  modules are loaded from CD into RAM and must be captured at runtime (see
  PLAN.md §5).

## 4. Integrity risks

- A `.bin` with audio sectors (`AUDIO`) or mixed tracks: the extractor uses
  the first data track. Files that live on the audio track (e.g. `CDDA1`,
  whose extent falls past the end of the data track) are not readable from
  there; that is expected.
- The undub ships audio and the `.cue` inside a single `.bin` with two
  `TRACK` entries; `cue_data_track()` takes the first data track, which is
  correct.
- Dumps with the wrong offset (e.g. `MODE1/2352` treated as `MODE1/2048`)
  produce garbage; PVD validation catches it.
- Protected or subchannel discs are unsupported; convert to standard
  cue/bin externally with `bchunk`/`cdrdao`.
