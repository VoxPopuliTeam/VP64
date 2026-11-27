# Fork #26 / #27: the Worker Planner crash on VP 5.5 with EUI (ticket 5092, 2026-12-01)

Fork issue #26 (beta 6, VP 5.5 modpack with EUI, EXE build 26577625, Linux/Proton): opening VP 5.5's Worker Planner
crashes the EXE every time, an access violation reading NULL on the main (UI) thread. Fork issue #27 (beta 6, VP 5.5
mods form with EUI, Windows): "Game crashed when clicking the hex grid icon", an access violation on one of the EXE's
render worker threads. Marks: `[C]` decompile or file read, `[L]` live, `[I]` inferred. Addresses are build 4390913
VAs (ImageBase 0x400000); no build 26577625 address is written here (D202). Two EUI icons look like a hex grid: the
Worker Planner's (top right, a hex with a road under a paint brush) and the minimap panel's Strategic View toggle
(bottom right, a honeycomb; tooltip "Toggles between the Strategic View and Normal Game View (F10)") [L, pictures of
2026-12-01]. Driver and readers:
`server/evidence/5092/` (README there).

## 1. Result

**#26 is a Vox Populi install mismatch that the EXE's own highlight code turns into a crash; the patch is not in the
faulting path, and the stock game (patch off) is exposed the same way [C + L].**

- VP 5.5's Worker Planner (`(1) Community Patch/Core Files/New UI/WorkerPlanner.lua`, upstream #13428) highlights plots
  with 18 named styles; 17 of them (`WorkerPlanSelected`, `WorkerPlanBuilt`, ... `WorkerPlanRouteStrategic`) exist only
  in VP 5.5's `Assets/DLC/VPUI/Core/Highlights.xml` (60 styles). VP 5.4.8's copy of that file has 43 styles and none of
  the 17 (`RoutePlannerCityConnection` is in both) [C, file reads of the Release-5.5 tree and of a 5.4.8 instance,
  2026-12-01; SHA-256 5.5 `d4faaa5934ee...`, 5.4.8 `8d6854d8bea3...`].
- The EXE loads `Highlights.xml` once per Overlay start-up into a hash map of style records; the
  `SerialEventHexHighlight` handler (0x574A00) looks the style up with the map's `operator[]` (0x755430), which on a
  miss inserts a record copied from an uninitialised stack buffer, then compares that record's first word (the style's
  name pointer) with `"ValidFireTargetBorder"` by an inline `strcmp`: **0x574B03 `mov al,[ecx]`** [C, decompile of build
  4390913; the same function in build 26577625 by a 16-byte unique match at the fault, `tools/exebuild/addr_match.py`].
  This is bug 0127's mechanism (`../02-exe-internals/disable-systems-and-masks.md`, "Hex highlights with the Overlay
  system off"), there reached through an empty map.
- **#26's fault is that instruction**: its proxy record (`exe-crash.txt`) names the EXE offset whose build-4390913
  equivalent is 0x574B03, a read of 0x00000000 on the main thread [C, the report's `exe-crash.txt` + the address map].
  The run had `[Renderer] ServerRenderer = 0` (no composite, no view-mask write: the EXE drew the world itself), so no
  renderer part of the patch was in play [C, the report's `vpproxy.log`].
- #26's player installed VP 5.5 as our `vp5.5-modpack-test` zip (fork release for issue #16), which carries only
  `VP_MODPACK/` (Mods, Override, UI, the package file; no `Highlights.xml`) [C, the zip's listing, the
  build's own copy of the release asset]; VP's installer lays `Assets/DLC/VPUI` (and EUI's `UI_bc1`) beside it. A player who drops the
  zip over an install made by VP 5.4.8's installer keeps the 5.4.8 `VPUI/Core/Highlights.xml` [I: the player's install
  was not listed; to confirm, ask for that file's size or SHA-256].

**#27: the same trigger is likely, not established [I].** The icon EUI shows for the Worker Planner (`DC45_WorkerPlanner.dds`,
(3a) EUI compatibility files) is a hex with a road under a paint brush, which a player can call a "hex grid icon". A
missed style leaves a record of stack garbage in the map; when the strcmp survives (the garbage word is readable), the
plot keeps that record and the EXE's overlay renderer later draws with its garbage type, texture and colour fields. #27's
fault is in the EXE's draw-list executor (build 4390913 0x8BF5B0, at 0x8BF643: `movzx eax, word [ecx+2]` with ecx a
garbage state pointer, read of 0x8B3F8D4A) on a render worker thread [C, decompile + the report]. Whether the player's
VPUI is 5.4.8's, and which icon they clicked, are open (questions asked on #27).

## 2. Live checks (c5h-55-mpk, EXE 26577625, VP 5.5 modpack + EUI, save copy MPK55-STD-T0019, 2026-12-01) [L]

The style map was read by `server/evidence/5092/stylemap.py` (ReadProcessMemory: count and names only).

| Arm | VPUI Highlights.xml | Patch | Style map after load | Worker Planner / planner styles | EXE |
|---|---|---|---|---|---|
| S1 10:28 | VP 5.5 (60) | off (VP's own 32-bit DLL, -ia build) | 60, all 17 planner styles | opened (interface mode 25), no insert | alive |
| P1 10:45 | VP 5.5 (60) | 0.1b6 by its installer (ServerRenderer = 1; the composite never inserts on this test instance, runbook trap 0865) | 60 | opened, no insert | alive |
| P2 11:07 | VP 5.4.8 (43), swapped in after a SHA-256 backup | 0.1b6 | 43, the 17 missing | opened; one `WorkerPlanSelected` highlight from the Lua channel inserted a record (count 44) whose first word points at junk bytes ("dM-*"); three more left on: 46 records, EXE alive 30 s | alive (the stack word was readable: the lottery of bug 0127) |
| P3 11:15 | VP 5.4.8 (43) | 0.1b6 | 43 | opened, then a posted click on a revealed plot: the planner's own update selected it (`SelectPlot` -> `WorkerPlanSelected`), count 44, the new record's first word again junk; no selection outline drawn; alive 60 s | alive |
| S2 11:23 | VP 5.4.8 (43) | off (the installer's removal, VP's -ia DLL) | 43 | the same click: count 44, first word junk; no selection outline; alive 30 s | alive |

**What the live runs settle:** the insert of an uninitialised style record for every planner style is the same with
the patch on and off; whether it then faults depends on the stack word the EXE copies, which differs by caller and by
system. On this Windows workstation it was a readable pointer in all four inserts; on #26's Linux/Proton system it was
NULL, every time. The fault itself was therefore not reproduced here; its site and mechanism are `[C]`, the trigger
`[L]`. The style map: build 4390913 global 0xCF0A48 (list head pointer at +8, count at +0xC; nodes `next`, `prev`,
key, then the record, whose first word is the interned name), read only.

## 3. Fix (proposal to the MC; no instruction bytes, D228)

No change of the patch's product code is needed for the cause: the patch is not in the faulting path, and the stock
game crashes the same way on such an install. The faulting code is the EXE's; filling its style map from the proxy
would need EXE code or the EXE's allocator (the map frees its nodes with the EXE's heap), and dropping unknown styles
would mean wrapping `Events.SerialEventHexHighlight` in every UI Lua state. The cause is the player's install, so the
fix is there, ranked:

1. **The installer** (`tools/installer`, outside this ticket's files; the MC filed it as ticket 5096 for beta 7, a
   warning page rather than a refusal; not in 0.1b6h1): before installing into a VP 5.5 layout (the CP mod has `Core Files/New UI/WorkerPlanner.lua`),
   read `<game>/Assets/DLC/VPUI/Core/Highlights.xml`; when it is missing or lacks `name="WorkerPlanSelected"`, stop with
   a message (and exit code) such as: "Vox Populi's interface files in Assets\DLC\VPUI are from an older Vox Populi (or
   missing). With them, VP 5.5's Worker Planner crashes the game, with or without this patch. Run Vox Populi 5.5's own
   installer once, then this one." Read only; it never writes VP's DLC folder. A failing-first test: a fixture game tree
   with the 5.4.8 file (and one with none) must refuse; the 5.5 file must pass.
2. **Our shared modpack** (fork release `vp5.5-modpack-test`, the source of #26's install): its text says "put VP_MODPACK
   into Assets\DLC". **Done in this ticket (MC #25938):** a corrected zip with VP 5.5's own `VPUI` beside `VP_MODPACK`
   (section 4a); the MC replaces the asset and the text.
3. **Known issue line** in the release notes until 1 ships, with the workaround below.
4. **Upstream (VP)**: none needed; VP's installer always lays VPUI 5.5. Lua cannot see the EXE's style map, so
   WorkerPlanner.lua cannot guard itself.

Rejected: a proxy-side guard that reads the map at game start and only logs (prevents nothing); swapping or writing VP's
DLC files from the installer (changes another product's files; the removal would have to restore them).

**Workaround** for #26 and #27 players: run Vox Populi 5.5's own installer (with EUI) once, or copy VP 5.5's
`Assets/DLC/VPUI/Core/Highlights.xml` over the old one; until then do not open the Worker Planner.

## 4. Replies for the fork issues (drafts for the MC)

**#26:** Thank you, the report folder pinned it down. The crash is in the game's own highlight code, not in the 64-bit
patch: Vox Populi 5.5's Worker Planner colours plots with highlight styles that only VP 5.5's interface files define
(`Assets\DLC\VPUI\Core\Highlights.xml`). When that file is still an older Vox Populi's, the game builds the missing styles
from garbage memory and crashes, with or without the patch. Our test modpack carries only the `VP_MODPACK` folder, so on
a game where VP 5.5's own installer has not run, the old file stays; that was our mistake. Fix: the test modpack's
release now carries VP 5.5's `VPUI` folder too: put both folders, `VP_MODPACK` and `VPUI`, into `Assets\DLC`
(replacing the old `VPUI`). Running Vox Populi 5.5's own installer once (with EUI) fixes it as well. Could you tell us whether your
`Assets\DLC\VPUI\Core\Highlights.xml` mentions `WorkerPlanSelected`? The next patch installer will check this file and
tell you before installing.

**#27:** Thank you for the crash files. Two icons look like a hex grid: the Worker Planner's (a hex with a road under a
paint brush, top right) and the Strategic View button (a honeycomb, bottom right beside the minimap). If it was the
Worker Planner's, the same cause as #26 fits your crash. Which one was it? Could you also check whether
`Assets\DLC\VPUI\Core\Highlights.xml` in your Civilization V folder mentions `WorkerPlanSelected`, and whether you
installed Vox Populi 5.5 with its own installer? If the file does not mention it, running VP 5.5's installer once fixes
it. Until then, please avoid that icon.

## 4a. The corrected test modpack zip (MC #25938 (b), 2026-12-01)

The MC ruled the cause out of 0.1b6h1 (stock crashes the same way) and had the zip fixed inside this ticket.
`server/evidence/5092/make_zip.py` copies the released zip (`VP-5.5-modpack-VP_MODPACK.zip`, SHA-256 `abea1097...`,
checked) byte for byte and joins VP 5.5's own `VPUI/` folder after its entries (10 files, each checked by SHA-256 and
size against the Release-5.5 tree's manifest; the zip writes paths with `\`, which Python's append mode would rewrite,
so the new entries are joined by hand in the same separator and one new end record written). Result
`VP-5.5-modpack-VP_MODPACK-VPUI.zip`, 125,610,178 B, SHA-256 `fcb2f8898f70b93efa92c0ea0d0ce5e7fc7cc0eb93d0db4ba63ed481f493889a`,
2,769 entries; read back by Python (CRC, hashes) and extracted by Windows' `tar` (2,753 files) [C]. Its `VP_MODPACK/`
equals c5h-55-mpk's file for file; EUI's `UI_bc1` differs between 5.4.8 and 5.5 in one file only
(`CityView/CityView.lua`), not added. The release text must say: put both folders, `VP_MODPACK` and `VPUI`, into
`Assets\DLC`.

Live check [L] (c5h-55-mpk, EXE 26577625; the instance first set to the player's state, VP 5.4.8's VPUI
`Highlights.xml`, then the zip's two folders laid over `Assets/DLC`):

| Arm | Style map | Worker Planner by its EUI icon (a click, top right) | plot click in the planner | minimap panel's hex icon (Strategic View toggle) twice | EXE |
|---|---|---|---|---|---|
| ZS 11:38, patch off (VP's -ia DLL) | 60, no insert after the clicks | opened (interface mode 25) | white selection outline drawn, map still 60 | strategic view and back | alive |
| ZP 11:43, 0.1b6 by its installer (ServerRenderer = 1) | 60, no insert | opened (mode 25) | white selection outline drawn, map still 60 | strategic view and back | alive |

Against S2 / P3 above (VP 5.4.8's VPUI): there the same click inserted a record and drew no outline. The sequence of
both arms, as `drv_5092.sh` phases: `vpui old`, `layzip`,
`map`, `click 0.972 0.0355` (the planner's EUI icon at 2560x1440), `click 0.55 0.5`, `key Escape`,
`click 0.8536 0.982` (twice), `alive`, `watch 20`.

## 5. Open

- #26: the player's VPUI file is not confirmed old (asked); the NULL word is `[C]` from the report, not reproduced here
  (the word was readable on this workstation in all four inserts).
- #27: trigger and VPUI version unconfirmed (asked); the render-thread fault through a garbage style record is `[I]`.
- The installer check (fix 1) is not built (outside this ticket's files): ticket 5096, beta 7.
- Not in 0.1b6h1 (MC #25938: stock crashes the same way). The corrected zip waits for the MC to replace the
  prerelease asset and its text.
