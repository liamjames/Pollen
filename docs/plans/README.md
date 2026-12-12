# Plans for M5-M9

Preparation for the milestones still to build, written while M4 waits for its checks on the module (2026-12-10). Each plan says what the milestone builds, in what order, what it needs from the hardware, and what is still open. The open questions were collected in **[DECISIONS.md](DECISIONS.md)**, one list with a recommended answer each, and all decided on 2026-12-11.

| Plan | Milestone | Screens |
|---|---|---|
| [M5.md](M5.md) | Clock tracker: follow-ups to PR #4 | [all-m5.png](../ux/plan/all-m5.png) (9) |
| [M6.md](M6.md) | Glitch engine (v0.3) | [all-m6.png](../ux/plan/all-m6.png) (22) |
| [M7.md](M7.md) | Full UX and I/O: CV, MIDI, saver (v0.5 beta) | [all-m7.png](../ux/plan/all-m7.png) (12) |
| [M8-M9.md](M8-M9.md) | Hardening (v0.9) and release (v1.0) | [all-m8.png](../ux/plan/all-m8.png) (1) |
| [SPLASH.md](SPLASH.md) | The power-up splash animation (built 2026-12-11) | [splash.gif](../ux/splash.gif), [splash-sheet.png](../ux/splash-sheet.png) |
| [NAV.md](NAV.md) | The page tab strip (decided and built 2026-12-11) | [nav-options.png](../ux/plan/nav-options.png) |
| [MATCH.md](MATCH.md) | The reference as a target on each knob; simpler capture; knob map (approved 2026-12-12, K1 becomes LOW; first part of M7) | [all-match.png](../ux/plan/match/all-match.png) (12) |
| [TARGETS.md](TARGETS.md) | Target-first UX for the whole module: presets carry targets, rolling targets, SHIFT layer, creative-only menus with DETAIL, the new ring (proposed 2026-12-12 with the user's knob map, decisions P1-P10) | [all-targets.png](../ux/plan/targets/all-targets.png) (17) |

## The proposed screens

`python3 tools/ux_plan.py` draws them to `docs/ux/plan/`, with `tools/ux_mock.py`'s pixel-accurate rules (libDaisy's fonts, whole-cell glyphs, nothing past row 31), so whatever fits there fits on the module. They are **proposals**: once a screen is agreed, it moves into `tools/ux_mock.py` (and UX.md) as the design reference, and then into `ui/`. Nothing in `ui/`, `core/` or `dsp/` changes with these plans.

The rules from UX.md they keep: one value big (11x18, ≤ 7 characters), 4x6 in capitals only, no inverted 4x6 (a small selection is outlined or underlined), every text region clipped, the panel at x 80-127.

## What the plans need from the module

The hardware questions that block design choices, in the order they are needed:

| Check | Needed by | How | Equipment |
|---|---|---|---|
| The clock tracker at PPQN 1, 4 and 24 (PR #4's module checks) | M5 | The CLOCK page's tempo and JIT figure from a clean clock on SYNC | A clock source |
| MIDI pins (A8 / A9, USART1) | M7 | A diagnostics build shows received bytes | A MIDI controller with TRS (or a DIN-to-TRS adapter of the right type, A or B) |
| CV out volts at -5 / 0 / +5 V, all six | M7 | A diagnostics build holds each out at fixed volts | Any multimeter (CV doesn't need calibrated audio gear) |
| In to out latency at each LOOKAHEAD | M8 | A click in, both channels recorded | An audio interface |
| The level at the jacks (M3's open Ceiling check) | M8 | A sine in, read the output | A scope or a calibrated interface |
