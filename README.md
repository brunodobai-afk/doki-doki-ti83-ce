# Doki Doki Literature Club — TI-83 Premium CE Edition

**By bruno (deepdev)**

A full-fidelity C port of **Doki Doki Literature Club** for the **TI-83 Premium CE** (eZ80, 320x240 256-color LCD), built with the **CEdev** toolchain.

Play the **entire story from start to finish** right on your graphing calculator—from Act 1's festival prep through Act 2's psychological glitches, Act 3 ("Just Monika") and all 55 topics, deleting `monika.chr` in the built-in virtual file manager, Act 4 (`ch40`), *"Your Reality"* scrolling lyrics, and Monika's final farewell letter.

---

## Can You Beat the Whole Game?

**Yes—100% start to finish:**
- **Act 1:** Full routes for Sayori, Natsuki, and Yuri, 20-word poem minigame with animated girl stickers, all character exclusives, poems, and the Act 1 ending.
- **Act 2:** Transition from Act 1 (`menu_art_s_break`, `1/64` ghost menu), corrupted scripts (`style.edited`), Natsuki/Yuri overlays, Act 2 poem game glitches (`1/6` eyes scare), rigged *"Monika."* menu, save wipe/anticheat checks, and the weekend progression into Act 3.
- **Act 3 ("Just Monika"):** Space classroom (`ch30_main`), all **55** Monika topics, Act 3 `"Monika"` corrupted poem minigame, `"Do not skip"` dialogue check, and reload reactions (`ch30_reload_0`–`4`) when quitting and relaunching.
- **Act 4 & Ending:** Open the in-game **`[Files]`** viewer during Act 3 and delete `characters/monika.chr` to trigger `ch30_end`, enter **Act 4 (`ch40_main`)** (both standard ending and `Clear All` golden ending), watch *"Your Reality"* lyrics + `poem_end`, and reach the post-credits reset prompt.
- **Secret Early Endings:** Deleting `monika.chr` (`ch0_kill`) or `sayori.chr` (`s_kill_early`) in `[Files]` before starting Act 1 triggers the original secret endings cleanly.

> **Hardware Note:** The TI-83 Premium CE has no audio hardware, so music and SFX play silently while preserving visual pacing, screen tears, palette inversions, flashes, BSOD, and fake traceback screens.

---

## Requirements & Footprint

- **Calculator:** TI-83 Premium CE (with **CE C libraries / `clibs`** installed: `LibLoad`, `GraphX`, `FileIOC`, `KeypadC`)
- **Free Archive Flash:** **~2.25 MB+** recommended (`DDLC.8xp` + 45 `.8xv` AppVars total **2,271,124 bytes / 2.17 MB**, leaving room for `DDLCSAVE` and TI-OS Archive Garbage Collect)
- **RAM Usage:** `42,002 bytes` static `.bss` (fits inside eZ80's ~60.7 KB BSS/heap region)

---

## Controls

| Key | Action |
| :--- | :--- |
| **`[2nd]`** / **`[entrer]`** | Advance text / Confirm choice / Select in menus & poem game |
| **`↑` `↓` `←` `→`** | Navigate choices, poem notebook columns, history, `[Files]`, and name entry grid |
| **`[f(x)]`** (`Hist`) | Open scrollable 40-line dialogue history |
| **`[fenetre]`** (`Skip`) | Toggle fast-skip mode *(respects Act 3 noskip rules)* |
| **`[zoom]`** (`Auto`) | Toggle auto-advance mode |
| **`[trace]`** or **`[annul]`** | Open Pause / 3-Slot Save & Load menu |
| **`[graphe]`** (`Files`) | Open DDLC Virtual File System (`characters/*.chr`, `hxppy thxughts.png`, secret `.txt` notes) |
| **`[suppr]`** (`Del`) | Delete selected `.chr` file inside `[Files]` *(delete `monika.chr` in Act 3 to progress!)* |
| **`[alpha]`** or **`[var]`** | Hide / show dialogue box to view full-screen artwork & CGs |

**How to Save & Quit Safely:** Press **`[trace]`** or **`[annul]`** -> optionally save in Slot 1–3 *(disabled during Act 3, like the original)* -> select **`Main Menu`** -> **`Quit`**.

---

## How It Works Under the Hood

1. **Custom Stack-Based VN Bytecode VM ([`src/vm.c`](src/vm.c), [`tools/compile_scripts.py`](tools/compile_scripts.py)):**
   All Ren'Py script ASTs are compiled offline into **35 ZX7-compressed bytecode blocks** (15,748 instructions; max uncompressed block `15,613 B`), loaded one block at a time into RAM.
2. **Zero-RAM-Copy Flash Scene Streaming ([`src/gfx_engine.c`](src/gfx_engine.c)):**
   Backgrounds (`320x240`, cropped 4:3 from 1280x720) decompress via `zx0`/`zx7` directly from Flash Archive AppVars into VRAM (`gfx_vbuffer`). All non-BG character layers, CG diffs, and GUI sprites are chunked (`<= 15,602 B`) into a single shared 16 KB buffer.
3. **Split 256-Color Palette ([`tools/build_assets.py`](tools/build_assets.py)):**
   - `0..23`: Fixed UI & 4-level anti-aliased text colors
   - `24..127`: Shared 104-color opaque-trained character palette
   - `128..255`: Swapped per scene for smooth hardware fades and `invert` flashes
4. **7 Anti-Aliased Proportional 2-Bit Fonts ([`tools/build_fonts.py`](tools/build_fonts.py)):**
   Packed into `DDLCFNT.8xv` (`25,190 B`) supporting italic `{i}`, red `{color}`, `style.edited` glitch characters, `{cps}`, `{space}`, `{w}`, `[player]` / dynamic variable expansion, and automatic multi-page dialogue pagination.

---

## Building from Source (For Developers)

> **Copyright Notice:** *Doki Doki Literature Club* artwork, fonts, and scripts belong to **Team Salvato** ([teamsalvato.com](https://teamsalvato.com/)). This repository provides only the C source code and asset/bytecode build scripts. To build the `.8xv` data AppVars, supply files extracted from your own legal copy of DDLC.

### Prerequisites
- **CEdev** toolchain (`ez80-clang`, `convbin`, `make`)
- **Python 3** with **Pillow** (`pip install pillow`)
- Extracted DDLC `.rpa` archives (`scripts.rpa` -> `_extracted/scripts/`, `images.rpa` -> `_extracted/images/`, `fonts.rpa` -> `_extracted/fonts/`)

### Build Steps
```powershell
# 1. Decompile .rpyc scripts into _extracted/decompiled/
python tools/decompile_all.py

# 2. Generate 2-bit anti-aliased font pack
python tools/build_fonts.py

# 3. Quantize, diff, chunk, and compress all graphics (ZX0/ZX7)
python tools/build_assets.py

# 4. Compile script ASTs into VM bytecode & generate src/script_ids.h
python tools/compile_scripts.py

# 5. Pack AppVars into bin/ (DDLCIDX, DDLCFNT, DDLCMET, DDLCS*, DDLCG*)
python tools/pack_appvars.py

# 6. Build bin/DDLC.8xp with CEdev (with CEDEV & PATH configured)
make

# 7. Run headless AppVar & full-story VM verification
python tools/verify_vm.py
```

---

## Credits

- **TI-83 Premium CE Port, C Engine & Tools:** **bruno (deepdev)**
- **Original Game:** *Doki Doki Literature Club!* by **Team Salvato**
- **Calculator Toolchain:** **CEdev** (Matt Waltz & contributors)
