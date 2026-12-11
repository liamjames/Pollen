# Page navigation: showing where you are in the ring

**Decided (the user, 2026-12-11): D2 + C, only while turning**, now built (UX.md, The tab strip; `ui::TabStrip`). This is the comparison it was chosen from. The options were drawn over the real `make screens` renders of main at f417284, so the pages under them are pixel-exact: [nav-options.png](../ux/plan/nav-options.png).

![Options](../ux/plan/nav-options.png)

**Recommended:** while the left encoder turns (and 1.5 s after), the header becomes a **tab strip** (the current page's tag inverted in the middle, two neighbours each side, in the same 6x8 as the tags) with a **1 px page rule** under it (a dot per page, a dash for this one). At rest the screen stays as it is. EQ gets the item position (`3/10`) it lacks.

## What's there now

| Level | Control | Position shown today |
|---|---|---|
| Pages (the ring) | Left encoder | Only the tag (`CMP`). Nothing says how many pages, which come next, or which way to turn. HOME and SCOPE have no tag at all. 9 pages today, 13 at v1.0 (GLITCH, CLOCK, CV, MIDI) |
| Items on an edit page | Right click | Footer: dots up to 5 items (`·■··`), else `3/14`. Works |
| Items on SCOPE | Right turn/click | `7/11` in the 2 s edit line. Works |
| Items on EQ | Right click | Nothing (10 items) |
| HOME views | Right turn | Nothing (3 views); minor, the view is obvious |

So the gap is the page ring: turning left is blind until the tag you want shows up, and with 13 pages that can be 6 detents the wrong way round.

## Pixel budget

| Page kind | Free at rest |
|---|---|
| Edit pages | Row 9 across the full width (header is rows 0-8, the big value starts at 10). x 112-127, rows 4-9 under the beat pips |
| EQ | Row 9; the plot's top-right corner is nearly always empty |
| SCOPE | Rows 0 and 6 |
| HOME | Rows 0-1 and 7 only; the meters start at row 8 |

There's no spare row anywhere for a permanent tab strip, so a permanent indicator has to be a counter or a 1 px rule.

## Options

| | What | For | Against |
|---|---|---|---|
| A | Today | Clean | The problem |
| B | `6/13` in 4x6 under the beat pips, always | Exact, cheap | 4x6 is up-close only; a second fraction next to the footer's `3/14` (which is which?); static pixels burn in |
| C | Page rule on row 9, always | Count and position at a glance | Under the parameter name the dash reads as an underline (`THRESH`, `LOW GAIN`); touches the big digits; the off-block tag box must shrink a row; static pixels |
| D | Tab strip in 4x6 while turning, pips kept | Shows neighbours and direction | 4x6 is hard to read at arm's length; no count |
| D2 | Tab strip in 6x8, full width, while turning | Readable like the tags themselves; shows what's next both ways and the wrap (SYS PRE before HOME) | Beat pips give way for 1.5 s; no count on its own |
| E | Full-screen page picker while turning (big name, `6/13`, a box per page) | Most readable | Hides the page while you scroll, so you can't recognise EQ's plot or COMP's bars; a third kind of overlay |
| F | Vertical item scrollbar at x 127 | Familiar | Eats a column from every panel (LIMIT's newest GR column, KNOBS' bars); vertical for a ring you turn sideways; items are mostly covered already |

## Chosen: D2 + C, only while turning

- **When:** any left-encoder detent; stays 1.5 s after the last one (the notice's timeout). A right-encoder turn or click, or a knob touch, ends it at once, so editing is never blocked.
- **Strip (rows 0-8):** the current tag inverted, centred; two tags each side in 6x8, wrapping round the ring. A page whose block is off has its tag outlined, as in its header. HOME and SCOPE get strip tags `HOM` and `SCP`.
- **Rule (row 9):** one dot per page in the ring (DEBUG appears when it's on), the current page a dash. Gives the count the strip can't.
- **HOME:** its meters start at row 8, so the strip takes the top row only, without the rule. **SCOPE:** the band covers its 4x6 header and the plot's top 3 rows for the 1.5 s.
- **At rest:** unchanged. No new static pixels (burn-in, UX.md), no clutter on the edit screen; the tag still says where you are.
- **EQ:** `3/10` (TILT is its tenth item) in the plot's top-right corner, in a cleared box.
- 30 frames a second while it shows (already the rule for the second after an encoder moves).
- **As built:** `TabStrip` in `ui/widgets.h` (strip and rule), `Ui::Navigating` and `kNavMs`, five `tabs-*` shots in `make screens`, `tabs-comp` checked against its mock-up in CI, UX.md and `ux_mock.py` updated. No audio or CPU impact.

If a permanent cue is wanted as well later, B is the least bad; try the strip on the module first.
