# Thunder Force V — Subsystems & Architecture

Technical reference for **Thunder Force V** (Sega Saturn, Japan `T-1811G`, `V1.002`) derived from static analysis in **Ghidra 12.1.4** (`SuperH:BE:32:SH-2`) and verified runtime telemetry dumps.

---

## 1. Recovery Overview

| Binary | Load Address | File Size | Ghidra Project | Symbol File | Functions | Code Bytes | Status |
|---|---|---:|---|---|---:|---:|---|
| `0KERNEL.BIN` (`1ST_READ.BIN`) | `0x06010000` | 42,003 B (`0xA413`) | `ghidra_proj/projectgauntlet` | [`config/symbols.txt`](../config/symbols.txt) | 283 | 25,622 B (61.0%) | 100.0% decompiled to C in `src/` |
| `GAME.BIN` | `0x06020000` | 234,688 B (`0x394C0`) | `ghidra_proj/projectgauntlet_game` | [`config/game_symbols.txt`](../config/game_symbols.txt) | 825 | 119,918 B (`0x1D46E`, 51.1%) | Ghidra symbols exported; statically recompiled in `recomp/` |

> **Note:** `ghidra_proj/projectgauntlet_game` is intentionally kept separate from `ghidra_proj/projectgauntlet` so `0KERNEL.BIN` analysis state is preserved untouched.

---

## 2. High Work RAM & Overlay Memory Map

All addresses are physical 29-bit Saturn bus addresses (`addr & 0x1FFFFFFF`). Code commonly accesses hardware registers through the SH-2 cache-through mirror (`0x20000000` base).

```mermaid
flowchart TD
    BIOS["0x06000000 - 0x06000FFF<br/>BIOS Vectors / Jump Table"]
    KERNEL["0x06010000 - 0x0601A412<br/>0KERNEL.BIN (42,003 B)<br/>Resident kernel, CD/SMPC/SCU/VDP helpers"]
    GAME["0x06020000 - 0x060594BF<br/>GAME.BIN (234,688 B)<br/>(Also shares slot with TITLE.BIN / OPENING.BIN)"]
    STATE["0x0608BE0C - 0x060C5810<br/>Global Game State, Score, Stage & HUD RAM"]
    RVR["0x060D3000 - 0x060E67FF<br/>Player Ship Overlay Slot<br/>RVR01.BIN / RVR02.BIN / RVR03.BIN"]
    STG["0x060E6800 - 0x060FFFFF<br/>Stage Logic Overlay Slot<br/>S00.BIN .. S07.BIN"]

    BIOS --> KERNEL --> GAME --> STATE --> RVR --> STG
```

### Hardware Peripheral Windows Referenced by Code

| Window | Physical Range | Cache-Through | Used By |
|---|---|---|---|
| BIOS Jump Table | `0x0600026C`–`0x06000354` | — | `0KERNEL.BIN`, `GAME.BIN` (e.g. `0x06000310` interrupt vector install) |
| SMPC | `0x00100000`–`0x0010007F` | `0x20100001`–`0x20100063` | `0KERNEL.BIN`, `GAME.BIN` (controllers, reset, clock, `MINIT`/`SINIT`) |
| Low Work RAM | `0x00200000`–`0x002FFFFF` | `0x20200000`+ | `GAME.BIN` (77 unique aligned constants; shared Master/Slave work buffers) |
| CD Block | `0x05800000`–`0x05898000` | `0x25810028`–`0x25898000` | `0KERNEL.BIN` (primary), `GAME.BIN` |
| SCSP Sound RAM | `0x05A00000`–`0x05A7FFFF` | `0x25A00000`–`0x25A004E1` | `0KERNEL.BIN` (`0x05A00000`), `GAME.BIN` (driver mailbox & commands) |
| SCSP Registers | `0x05B00000`–`0x05B00FFF` | `0x25B00400` | `GAME.BIN` |
| VDP1 VRAM / FB | `0x05C00000`–`0x05CBFFFF` | `0x25C00000`–`0x25C80000` | `GAME.BIN` (command tables, sprite/polygon textures) |
| VDP1 Registers | `0x05D00000`–`0x05D000FF` | `0x25D00000`–`0x25D00016` | `0KERNEL.BIN`, `GAME.BIN` |
| VDP2 VRAM / CRAM | `0x05E00000`–`0x05F7FFFF` | `0x25E00000`–`0x25F00C00` | `GAME.BIN` (scroll planes, palettes) |
| VDP2 Registers | `0x05F80000`–`0x05F801FF` | `0x25F80000`–`0x25F8000E` | `0KERNEL.BIN`, `GAME.BIN` |
| SCU Registers | `0x05FE0000`–`0x05FE00FF` | `0x25FE0000`–`0x25FE0098` | `0KERNEL.BIN`, `GAME.BIN` (DMA & interrupt mask/status) |

---

## 3. `0KERNEL.BIN` Architecture (`0x06010000`)

The boot executable loaded directly by `IP.BIN` (product `T-1811G`, release `19970606`, SHA-256 `28c991b6…`).

- **Code range:** `0x06010000`–`0x06019D01` (283 functions, 25,622 code bytes).
- **Entry point:** `_start` (`0x06010000`, `0x1A` bytes) → `FUN_06010020` (`0x5A6` bytes, main initialization).
- **Core responsibilities:**
  - **BIOS & Interrupt Setup:** Installs handlers via the Saturn BIOS vector table (`0x0600026C`, `0x06000300`–`0x06000354`).
  - **SMPC Control:** Directly accesses `0x20100001`–`0x20100039` for peripheral polling and system commands.
  - **CD Block & File Loader:** Drives `0x25810028`, `0x25818000`, `0x25890008`–`0x25898000` to read ISO9660 overlays into High Work RAM.
  - **SCU & VDP Initialization:** Writes SCU (`0x25FE0000`–`0x25FE0080`), VDP1 (`0x25D00002`–`0x25D00016`), and VDP2 (`0x25F80000`).
  - **Overlay Dispatch:** Transfers control to the active main overlay at **`0x06020000`** (`TITLE.BIN`, `OPENING.BIN`, or `GAME.BIN`).
  - **Resident Services:** `GAME.BIN` calls back into `0KERNEL.BIN` directly (36 unique references in `0x06010774`–`0x06011640` including `0x06010774`, `0x0601129C`, `0x0601142C`–`0x060114B2`, `0x06011510`, `0x06011640`).

---

## 4. `GAME.BIN` Architecture (`0x06020000`)

`GAME.BIN` is the primary gameplay engine overlay (234,688 bytes, `0x06020000`–`0x060594BF`). Ghidra auto-analysis seeded from `_start` (`0x06020000`) recovers **825 functions** covering **119,918 code bytes** (`0x1D46E`, **51.10%** of the image; the remaining bytes are literal pools, pointer/string tables, geometry/lookup data, and alignment padding).

### Code Density by `0x4000`-Byte Region

| Address Range | Functions | Code Bytes | Notes |
|---|---:|---:|---|
| `0x06020000`–`0x06023FFF` | 84 | 12,508 | CRT0, Slave SH-2 setup, SMPC/BIOS hooks, SCSP init |
| `0x06024000`–`0x06027FFF` | 107 | 11,096 | VDP1/VDP2 managers, SCU interrupt/DMA helpers |
| `0x06028000`–`0x0602BFFF` | 82 | 9,878 | SCU DMA channels, VDP frame sync, CD/overlay loader (`0x0602BFA4`) |
| `0x0602C000`–`0x0602FFFF` | 12 | 1,586 | Stage state & data access helpers |
| `0x06030000`–`0x06033FFF` | 33 | 3,748 | Core gameplay helpers |
| `0x06034000`–`0x06037FFF` | 91 | 7,598 | VDP2 helper (`0x06034E5C`), entity/actor routines |
| `0x06038000`–`0x0603BFFF` | 54 | 9,090 | HUD renderer (`0x06039E44`), weapon/speed/lives HUD updaters |
| `0x0603C000`–`0x0603FFFF` | 56 | 7,798 | Gameplay & collision/input logic |
| `0x06040000`–`0x06043FFF` | 24 | 12,738 | Large entity/physics/render routines (`0x060428AE`, `0x06043ADC`) |
| `0x06044000`–`0x06047FFF` | 43 | 8,782 | Effects, weapons, enemy/boss support |
| `0x06048000`–`0x0604BFFF` | 98 | 12,368 | Largest function `FUN_0604a600` (2,630 B) |
| `0x0604C000`–`0x0604FFFF` | 58 | 10,294 | Stage/object routines |
| `0x06050000`–`0x06053FFF` | 72 | 11,414 | SCSP/sound driver interface (`0x06052E94`, `0x060530BE`, `0x06053B36`) |
| `0x06054000`–`0x06057FFF` | 11 | 1,020 | Overlay table setup (`0x06054962`) + filename/string pools (`0x06054BB4`–`0x06055ABF`) |

---

## 5. Major Subsystems in `GAME.BIN`

### 5.1 Entry / CRT0 & Slave SH-2 Setup

| Address | Symbol | Size | Role |
|---|---|---:|---|
| `0x06020000` | `_start` | `0x1A` | Clears `r0`–`r3`, `r6`–`r7`, saves `pr`, dispatches to `0x06020BD0` |
| `0x06020A08` | `FUN_06020a08` | `0x132` | SMPC handshake helper (`0x2010001F` `COMREG`, `0x20100063` `SF`) |
| `0x06020BD0` | `FUN_06020bd0` | `0x72` | Main startup initialization & SMPC setup |
| `0x06020D42` | `FUN_06020d42` | `0x5A` | Slave SH-2 / interrupt bootstrap region (covers `0x06020E14`; literal pool `0x06020EC0`–`0x06020EF8` references BIOS `0x06000310`, cache-through `0x20000000`, and handlers `0x06020DD4`–`0x06020E04`, `0x060276A0`/`0x060276A8`/`0x060277C0`) |
| `0x06020EFC` | `FUN_06020efc` | `0x164` | Slave SH-2 synchronization / SMPC control routine (contains `0x06020F20`; literal pool `0x06021058`–`0x0602105C` accesses `0x20100063`/`0x2010001F`) |

### 5.2 VDP1 & VDP2 Managers

| Address | Symbol | Size | Registers Referenced |
|---|---|---:|---|
| `0x060262BC` | `FUN_060262bc` | `0x504` | VDP2 `0x25F8000E` (`RAMCTL`/VRAM config) |
| `0x060269E4` | `FUN_060269e4` | `0x08` | VDP1 `0x25D00000`–`0x25D0000C`, VDP2 `0x25F80000`, `0x25F80004`, SCU DMA `0x25FE0020`–`0x25FE0034` (thunk/table stub) |
| `0x06026D8A` | `FUN_06026d8a` | `0x08` | VDP1 `0x25D00004` (`PTMR`) |
| `0x06026E40` | `FUN_06026e40` | `0x128` | VDP1 `0x25D00004` |
| `0x0602709A` | `FUN_0602709a` | `0x08` | VDP1 `0x25D00004`, `0x25D0000C`, `0x25D00010` |
| `0x060273B6` | `FUN_060273b6` | `0x3A` | VDP1 `0x25D00002`, VDP2 `0x25F80000` (`TVMD`) |
| `0x06027418` | `FUN_06027418` | `0x168` | VDP1 `0x25D00002`–`0x25D00016`, VDP2 `0x25F80000` |
| `0x06029018` | `FUN_06029018` | `0xA8` | VDP1 `0x25D00002`–`0x25D00016`, VDP2 `0x25F80000` |
| `0x06034E5C` | `FUN_06034e5c` | `0x5C` | VDP2 `0x25F8000E` |

### 5.3 SCU Interrupt & DMA Helpers

| Address | Symbol | Size | Registers Referenced |
|---|---|---:|---|
| `0x0602466E` | `FUN_0602466e` | `0x06` | SCU DMA CH0 `0x25FE0000`–`0x25FE0014` |
| `0x06027E0C` | `FUN_06027e0c` | `0x70` | SCU DMA enable/control `0x25FE0010`, `0x25FE0030`, `0x25FE0050`, DSP `0x25FE0080`, `0x25FE0098` |
| `0x06027EFE` | `FUN_06027efe` | `0x20` | SCU `0x25FE0010` |
| `0x06027FE2` | `FUN_06027fe2` | `0x0E` | SCU `0x25FE0030` |
| `0x06028086` | `FUN_06028086` | `0x20` | SCU `0x25FE0050` |
| `0x060281BA` | `FUN_060281ba` | `0x20` | SCU DSP `0x25FE0080` |
| `0x06028240` | `FUN_06028240` | `0x38` | SCU DSP `0x25FE0080`–`0x25FE008C` |
| `0x060282E4` | `FUN_060282e4` | `0x88` | SCU DSP `0x25FE0090`–`0x25FE0098` |

### 5.4 Sound / SCSP Driver Interface

| Address | Symbol | Size | SCSP Addresses Referenced |
|---|---|---:|---|
| `0x060205FC` | `FUN_060205fc` | `0x56` | `0x25A004E0`, `0x25A004E1` (sound driver mailbox/status flags) |
| `0x06052E94` | `FUN_06052e94` | `0x100` | `0x25A00000`, `0x25A00400`, `0x25A00404`, `0x25A00408`, `0x25A00412`, `0x25A00414` (command ring/init) |
| `0x060530BE` | `FUN_060530be` | `0x52` | `0x25A00418` |
| `0x06053B36` | `FUN_06053b36` | `0x6A` | `0x25A00000` |

### 5.5 HUD Renderer & Weapon Name Table

- **HUD Weapon Renderer:** `FUN_06039e44` (`0x06039E44`, size `0x10A`), literal pool at **`0x06039F5C`** referencing:
  - `0x060C5804`, `0x060C57DE` (active weapon index), `0x060BCFBA`
  - `0x060C580A`, `0x060C57E0` (weapon level), `0x060BCF18`
  - `0x060297B0` (thunk to `FUN_06020716`, text/draw routine)
  - `0x060580CC` (weapon name pointer table)
- **Related HUD State Functions:** `0x06039B1E` (`0x060C57DC`), `0x0603A134` / `0x0603A1C0` / `0x0603A72A` / `0x0603AB58` (`0x060C57E8`), `0x0603A8C4` (`0x0608BE1C`, `0x060BCF12`, `0x060C57DC`, `0x060C57DE`, `0x060C57E0`, `0x060C57E8`).

#### Weapon Name Pointer Table (`0x060580CC`)

| Index | Table Entry | String Address | Text |
|---:|---|---|---|
| 0 | `0x060580CC` | `0x06055078` | `" Twin shot"` |
| 1 | `0x060580D0` | `0x06055084` | `" Back shot"` |
| 2 | `0x060580D4` | `0x06055090` | `"      Wave"` |
| 3 | `0x060580D8` | `0x0605509C` | `"Free range"` |
| 4 | `0x060580DC` | `0x060550A8` | `"    Hunter"` |
| 5 | `0x060580E0` | `0x060550B4` | `"     Blade"` |
| 6 | `0x060580E4` | `0x060550C0` | `"  Rail gun"` |
| 7 | `0x060580E8` | `0x06055090` | `"      Wave"` |
| 8 | `0x060580EC` | `0x0605509C` | `"Free range"` |
| 9 | `0x060580F0` | `0x060550A8` | `"    Hunter"` |

### 5.6 CD / Overlay Loader & Disc Assets

- **Overlay Dispatcher:** `FUN_0602bfa4` (`0x0602BFA4`, size `0x1C8`) directly references both dynamic overlay slots:
  - **Ship overlay (`RVR01..03.BIN`):** `0x060D3000`, `0x060D3004`
  - **Stage overlay (`S00..S07.BIN`):** `0x060E6800`, `0x060E6A00`, `0x060E6A04`, `0x060E6A08`
- **Asset & Overlay Table Handler:** `FUN_06054962` (`0x06054962`, size `0x1E8`) references the embedded filename pool at `0x06054BB4`–`0x06054F48`:
  - Core/map binaries: `TF5_MAP.BIN`, `TF5MAIN.BIN`, `TF5MAINM.BIN`
  - Common packs: `SYSTEM.PAC`, `COMMON2.PAC`, `COMMON3.PAC`
  - Stage & boss packs: `STAGE00.PAC`–`STAGE07.PAC`, `BOSS00.PAC`–`BOSS07.PAC`
  - Player demos: `PLYDEMO0.BIN`–`PLYDEMO7.BIN`
  - Stage scripts/data: `TF5_ST1.BIN`–`TF5_ST5.BIN`, `TF5_ST67.BIN`, `TF5ST1M.BIN`–`TF5ST5M.BIN`, `TF5ST67M.BIN`
  - Player ship overlays (`0x060D3000`): `RVR01.BIN`, `RVR02.BIN`, `RVR03.BIN`
  - Stage code overlays (`0x060E6800`): `S00.BIN`–`S07.BIN`

### 5.7 Largest Functions in `GAME.BIN`

| Address | Symbol | Size (hex) | Size (bytes) |
|---|---|---:|---:|
| `0x0604A600` | `FUN_0604a600` | `0x0A46` | 2,630 |
| `0x06043ADC` | `FUN_06043adc` | `0x0636` | 1,590 |
| `0x0603E8E8` | `FUN_0603e8e8` | `0x058E` | 1,422 |
| `0x060428AE` | `FUN_060428ae` | `0x0548` | 1,352 |
| `0x060262BC` | `FUN_060262bc` | `0x0504` | 1,284 |
| `0x060523BA` | `FUN_060523ba` | `0x04D0` | 1,232 |
| `0x0604571C` | `FUN_0604571c` | `0x04C2` | 1,218 |
| `0x06044760` | `FUN_06044760` | `0x049C` | 1,180 |
| `0x06048052` | `FUN_06048052` | `0x044A` | 1,098 |
| `0x060431E4` | `FUN_060431e4` | `0x0446` | 1,094 |

---

## 6. Verified High Work RAM Telemetry Addresses

All values are **big-endian** in High Work RAM (`0x06000000` base), verified against Stage 1 live RAM dumps and `recomp/src/host/telemetry.h`.

| Address | Type | Field | Notes |
|---|---|---|---|
| `0x0608BE0C` | `u32` | Current stage number | `1`–`7` |
| `0x0608BE1C` | `u32` | Player score | Referenced by `0x060292AC`, `0x0602BAFC`, `0x0602C348`, `0x0603A8C4` |
| `0x0608BE24` | `u32` | Stage frame counter | Referenced by `0x0602BF26`, `0x0602C4B4` |
| `0x060BCF12` | `u16` | Ship lives mirror | Referenced by `0x0603A8C4` |
| `0x060BCF1E` | `u16` | CRAW / power-up state | Low 2 bits encode active CRAW count (`0`–`3`) |
| `0x060BCFB2` | `u16` | Stage active flag | Non-zero while stage is active |
| `0x060C57DC` | `u16` | HUD lives (`LEFT`) | `0xFFFF` when outside active gameplay |
| `0x060C57DE` | `u16` | Active weapon index | `0`=Twin Shot, `1`=Back Shot, `2`=Wave, `3`=Free Range, `4`=Hunter |
| `0x060C57E0` | `u16` | Active weapon level | `0`=Normal, `1+`=Over Weapon / powered |
| `0x060C57E8` | `u16` | Ship speed setting | `0`=25%, `1`=50%, `2`=75%, `3`=100%; `0xFFFE` when inactive |

---

## 7. Related Documentation

- [`docs/DISC_FORMAT.md`](DISC_FORMAT.md) — ISO9660 layout and `IP.BIN` format
- [`docs/SATURN_HW_MAP.md`](SATURN_HW_MAP.md) — Sega Saturn hardware register & bus reference
- [`recomp/src/host/telemetry.h`](../recomp/src/host/telemetry.h) — Live Work RAM telemetry reader for the 16:9 cockpit bezel
- [`config/symbols.txt`](../config/symbols.txt) — `0KERNEL.BIN` symbol table (283 functions)
- [`config/game_symbols.txt`](../config/game_symbols.txt) — `GAME.BIN` symbol table (825 functions)
