# Switch 2 changes: our branch of nfsmw-nx2

This file records **every change we make** to the code, the tools and the build, why we made it, how it was checked and how to undo it. It is meant to be read months later by someone who was not there.

It is a working log, not a manual. When a build recipe is stable it moves to `docs/` or to a short `SWITCH2.md`.

## 0. Rules

1. **One change = one git commit = one entry in section 2.** The commit message starts with the entry ID, for example `C-003: menu language setting`.
2. Entries are written **before or together with** the commit, not weeks later.
3. A change counts as **verified** only after it ran on the console. Until then its status is `built` or `untested`.
4. **Never commit anything made from the game**: game files, generated C++ (`app/generated`), the shader library (`nfsmw_shaders.nfsp`), NROs, logs, extracted discs. The upstream project follows the same rule and `assets/` is ignored by git.
5. Before every push, check what our own commits touch (see section 6).
6. License: this project is GPL-3.0 (inherited from NFSMW Recompiled). Keep upstream notices and credits.

### Entry template

```
### C-000 Short title
- Status: planned | in progress | built | verified on hardware | reverted
- Date / commit: YYYY-MM-DD, <hash>
- Files: path/one, path/two
- Why: the problem, with the log line or symptom that showed it
- What: what the change does, in a few sentences
- Check: how it was verified (command, log line, behaviour on the console)
- Undo: git revert <hash>   (and anything else needed)
- Notes: risks, open points, upstream issue links
```

## 1. Baseline (fill in once, then keep up to date)

| Item | Value |
| --- | --- |
| Original project | StevensND/nfsmw-nx (Switch 1 port). The fork is based on upstream commit `20f8dc1` (merge of PR #30, which also brought a Linux/WSL build route: `docs/building-linux.md`). Upstream head at baseline: `TODO` |
| Switch 2 fork we build on | githubuser77777/nfsmw-nx2, branch `githubuser77777-switch-2-port` (default), tip `900e8bd`. The port itself is the single commit `0480e47` "Port NFSMW to Switch 2" |
| Our branch | `TODO` |
| Date of baseline | 2026-12-10 |
| PC | WSL2 Ubuntu 26.04.1 LTS, 15 GB RAM visible to WSL, 20 threads, 905 GB free, cmake 4.2.3, ninja 1.13.2, python 3.14.4, clang: `clang-20` available in apt, not installed yet |
| Devkit | ounce-devkit `TODO` (libounce and `portlibs/switch2` are installed) |
| Console | Switch 2, firmware `TODO`, kaiHEN `TODO` |
| Game edition | Xbox 360, `default.xex` 3,944,448 bytes, SHA-256 `23ece29d18724ea28971d52f936964d127148bd2359ff24795da7442b9069bf4`. Confirmed as "PAL (German)" by the manifest of StevensND's installer (`xex_sha256` matches; `image_sha256` `0186889011c11d6d6679363ae53675d1e2e471c57d4f55bafef838ab7d6a5716`, `code_sha256` `4f0b2a88dc6310e1c4470985d3c2ada04a7a505e0c125bd4565a90271ef5b660`). The Switch 2 installer's manifest had no match at the URL we tried |
| Second edition (optional) | NTSC-U, SHA-256 `TODO` |

## 2. Change log

Newest entry last. IDs are never reused.

### C-001 Build the PAL German edition for Switch 2
- Status: in progress
- Why: the fork's Switch 2 work was played on hardware with the USA edition. We want the German disc.
- What: PAL German is the same compilation as the PAL Spanish reference (only five instructions that load the language constant and some strings differ), so no edition tree is made: the reference tree `app/` is used with the German executable as its game root (`assets/game_root`, a symlink to our disc folder outside the repo). Steps: fetch the third-party libraries, build the host code generator with clang-20, run `tools/codegen.sh app`, then configure and build in a separate folder with `-DREXGLUE_PLATFORM_SWITCH2=ON -DNFSMW_PGO=` (no PGO on Switch 2, as the fork's `docs/building.md` says).
  - No Mesa step: for Switch 2 `sdk/cmake/rexglue_switch.cmake` points the driver at `$DEVKITPRO/portlibs/switch2` (OunceVK) by itself.
  - Do not source `switch2vars.sh` for this build, and unset `CFLAGS CXXFLAGS CPPFLAGS LDFLAGS LIBS ARCH`: its exported flags would be added to the ones of the toolchain file.
  - CMake 4.2 may reject old `cmake_minimum_required` lines in third-party code: configure with `-DCMAKE_POLICY_VERSION_MINIMUM=3.5` if needed.
  - Shaders (`nfsmw_shaders.nfsp`), `game_root/` and `nfsmw.toml` come from the upstream installer page run on the German disc. Only the NRO is ours.
- Check: build succeeds, `_start` is at address 0 (`aarch64-none-elf-nm`), `python3 tools/comprobar_clave_textura.py` passes, the game starts to the main menu on the console.
- Notes: the fork's memory backend is experimental (a single heap arena of about 3 GiB, mirrored 360 addresses folded in software, no page protection or write watches). Expect problems in scenes that depend on those.

### C-002 Switch 2 build fixes found while testing
- Status: planned
- Why: fill in per problem: add one sub-entry (C-002a, C-002b, ...) for each fix, with the log line that showed it.

### C-002a Audio server rescue loop & thread priority diagnostics on Switch 2
- Status: in progress
- Date / commit: 2026-12-11, working tree
- Files: app/src/nfsmw_audio_servidor.cpp, app/src/nfsmw_hilos_switch.cpp
- Why: distorted/scratchy audio ("robotic audio") accompanied by `[audio] el hilo servidor lleva 250 ms sin avanzar; entra en rescate ... ms_sin_entrega=...` in the log[cite: 1].
- What: analyzed the 2-packet audio ring (`R`/`W`, states 0/1/2), `EsperarPaqueteServidor` (`nfsmw_audio_esperar_servidor_ms`), rescue slot release (`nfsmw_audio_rescate`), and `PrioridadHiloActual` (`svcSetThreadPriority` + `threadGetCurHandle` in `libounce`)[cite: 1, 2].
- Check: verified `libounce` declarations (`threadGetCurHandle`, `svcSetThreadPriority`) and CVar wiring; no `hilo servidor de audio` line appeared in `nfsmw_001.log` yet.
- Undo: revert changes in `app/src/nfsmw_audio_servidor.cpp` and `app/src/nfsmw_hilos_switch.cpp` once modified.
- Notes: forced slot release in rescue mode can cause buffer/packet discontinuities; test `nfsmw_audio_rescate` / `nfsmw_audio_esperar_servidor_ms` in `nfsmw.toml` and verify whether `PrioridadHiloActual` runs and succeeds on hardware[cite: 1].

### C-003 Menu translation & persistent FPS HUD across all overlays
- Status: built
- Date / commit: 2026-12-12, working tree
- Files: sdk/include/rex/ui/overlay/debug_overlay.h, sdk/src/ui/overlay/debug_overlay.cpp, sdk/src/ui/overlay/settings_overlay.cpp, sdk/src/ui/overlay/achievements_overlay.cpp, sdk/src/ui/overlay/console_overlay.cpp, sdk/src/ui/overlay/achievement_toast.cpp
- Why: the debug overlay and surrounding ReXGlue UI overlays (`Settings`, `Achievements`, `Console`, `Achievement Toast`) had hardcoded English/Spanish strings, and FPS stats disappeared once the debug overlay was closed.
- What:
  - Added `UiLang` (`kEs`, `kEn`, `kDe`) and `GetActiveUiLang()` in `debug_overlay.h` / `debug_overlay.cpp`, detecting the Switch console system language (`setGetSystemLanguage`) in `auto` mode with fallback to Spanish/English.
  - Registered hot-reload CVars `persistent_fps` (Boolean, category `Graphics`) and `console_language` (String, category `Console`, values `auto`, `de`, `en`, `es`) via `EnsureNfsmwSettingsCvarsRegistered()`, keeping ASCII-safe strings (`ae`/`oe`/`ue`) for font glyph compatibility.
  - Added `PersistentFpsDialog` so the FPS/frame-time HUD stays visible when the debug menu is closed.
  - Translated all visible labels, window titles, tooltips, and prompts across `debug_overlay.cpp`, `settings_overlay.cpp`, `achievements_overlay.cpp`, `console_overlay.cpp`, and `achievement_toast.cpp` into German, English, and Spanish.
  - Cleaned up namespace nesting around `EnsureNfsmwSettingsCvarsRegistered()` and `GetDebugStrings()` in `debug_overlay.cpp`.
- Check: `~/nfsmw-nx2/tools/build_switch2.sh` compiles cleanly and packages `nfsmw.nro`; hardware test on Switch 2 pending.
- Undo: `git checkout -- sdk/include/rex/ui/overlay/debug_overlay.h sdk/src/ui/overlay/debug_overlay.cpp sdk/src/ui/overlay/settings_overlay.cpp sdk/src/ui/overlay/achievements_overlay.cpp sdk/src/ui/overlay/console_overlay.cpp sdk/src/ui/overlay/achievement_toast.cpp`
- Notes: verify all overlay dialogs, language switching (`auto`/`de`/`en`/`es`), and `nfsmw.toml` persistence on Switch 2 hardware before marking `verified on hardware`.

## 3. Hardware test log

| Date | Build (commit) | kaiHEN | Edition | Result | Notes |
| --- | --- | --- | --- | --- | --- |
| | | | | | |

Keep the relevant log excerpt (a few lines, no game paths that identify you) in the notes column or in a file under `docs/logs/`.

## 4. Findings and decisions

Facts we relied on, with where they came from.

- Need for Speed: Most Wanted (2005), **Xbox 360** version. The PowerPC code of `default.xex` is recompiled to C++ with ReXGlue and drawn by a native Vulkan renderer. Source: StevensND/nfsmw-nx README.
- The original port targets the Switch 1 (devkitA64, libnx, NVK from mesa-switch). Source: same README and `docs/building.md`.
- Every language edition is a separate `default.xex`. The installer picks the build by the SHA-256 of that file. Source: `docs/editions.md`.
- The Switch 2 fork uses ounce-devkit; its README says the USA edition was played on hardware and compatibility is incomplete. Source: githubuser77777/nfsmw-nx2 README (as seen in a search excerpt).
- The fork's Switch 2 work is one commit (`0480e47`) on top of upstream: 69 files, +2105 / -133 lines (`git diff --stat upstream/main...origin/githubuser77777-switch-2-port`). Visible in the stat: a new `sdk/src/core/memory_switch2.cpp` (159 lines), changes to `guest_memory_switch.cpp`, `memory_switch.cpp`, `threading_switch.cpp`, `sdk/src/system/xmemory.cpp`, the codegen template `sdk/resources/templates/codegen/pch_h.inja`, the toolchain file `tools/switch/cmake/switch-devkitA64.cmake`, `tools/codegen.sh`, the Vulkan device, instance and provider files, tests `tools/tests/switch2_*.cpp`, and USA-specific profile tools (`tools/perfil_virtual_usa.py`, `tools/perfil_vista_usa.py`). The first ~29 files of the stat were not seen. Reading these is the first job (open question 1 below).
- WSL notes: Ubuntu 26.04 with Python 3.14 and cmake 4.2 is very new, expect small script breakages. The build guide asks for about 16 GB RAM; WSL sees 15 GB. This is the RAM of the PC that compiles the game (about 144 MB of generated C++ plus link-time optimisation), not the console's.
- Memory design of the fork (read from the diff, not yet tested by us): on Switch 2 `sdk/src/core/memory_switch2.cpp` replaces the Switch 1 mapping code. It keeps one flat guest arena from `memalign` (64 KiB aligned), further blocks also from `memalign`, and does not support file views (the code calls it a "folded guest arena"; a new header `sdk/include/rex/memory/guest_address.h` and a changed codegen template `pch_h.inja` fold guest addresses into the arena). Host page protection and write watches are not available. The old Switch 1 path in `guest_memory_switch.cpp` now refuses to start on Switch 2 when the privileged SVCs 0x73, 0x74, 0x75, 0x77 and 0x78 are not hinted ("a Switch 2 guest-memory backend is required"). This is the same idea as our NFSU ports (guest memory from the heap, no aliasing), with address folding added.
- Build route: `docs/building-linux.md` (Ubuntu 24.04 in WSL 2, USA edition). It needs clang-20, lld-20 and devkitPro with `switch-dev`, `switch-libexpat`, `switch-libzstd`, `switch-zlib`. Its step 5 builds the Switch 1 NVK driver from mesa-switch; on Switch 2 the driver is OunceVK from the devkit, so we expect to skip that step and point the build at `$DEVKITPRO/portlibs/switch2` (as in our NFSU2 Vulkan build). Switch 2 is selected with `-DREXGLUE_PLATFORM_SWITCH2=ON` (a cache variable of `tools/switch/cmake/switch-devkitA64.cmake`); `-DNFSMW_SWITCH2_DIAGNOSTICS=ON` adds extra logging.
- `tools/codegen.sh` in the fork also runs `tools/optimizar_estado.py` (Switch 2 effect-state address translation; other editions need `--tabla`). The repository has a German PGO profile folder, `pgo/pal_de`.

Lessons from our NFSU1 and NFSU2 ports that **may** apply here (not yet checked in this code base):

- kaiHEN grants no code-memory or shared-memory SVCs. The guest memory window has to come from the process heap, and second views of a mapping cannot alias.
- Switch 1 only code (clock control, SaltyNX, the loader screen) crashed right after start on the Switch 2.
- Start with title takeover (hold R) and log every line to the card while hunting a crash (a synchronous log), because kaiHEN gives no crash report.

## 5. Open questions

- How is the German edition built: with `tools/editions/crear_arbol.py` and `build_edition.sh`, or by running the code generator on the German `default.xex` inside `app/`? (read `docs/editions.md`, section "Building the USA edition with only a USA executable", and `tools/editions/`)
- Does the folded arena cover everything the renderer needs without write watches? The fork says compatibility is incomplete.
- Does the shader library made by the upstream installer work with OunceVK?
- Which kaiHEN and devkit versions does the fork expect?

## 6. Before you push

List the files touched by our own commits and make sure none comes from the game:

```bash
git log --name-only --pretty=format:'--- %h %s' HEAD --not upstream/main origin/<fork-branch>
```

Expected: only source, scripts and documentation. Anything under `assets/`, `app/generated/`, `*.nro`, `*.nfsp`, logs or extracted discs means: stop, do not push.

## 7. Credits

- Electronic Arts and EA Black Box: the game. Unofficial fan project, no affiliation.
- StevensND/nfsmw-nx: the Switch port this is based on, itself based on madelrandel-blip/NFSMW-Recompiled.
- githubuser77777/nfsmw-nx2: the Switch 2 build.
- ReXGlue (Tom Clay) and XenosRecomp (hedge-dev).
- ouncebrew: kaiHEN, ounce-devkit, libounce, OunceVK.
