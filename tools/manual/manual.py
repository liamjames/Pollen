#!/usr/bin/env python3
"""Pollen's user manual and quick reference, kept in step with the code.

    manual.py build    docs/manual/*.md -> build/manual/Pollen-manual.html, and the
                       quick reference -> build/manual/Pollen-quick-reference.html
    manual.py check    fails if the manual disagrees with the code: a range or default
                       in a page table, a parameter missing from the pages, a stale
                       screen in docs/manual/img or a stale appendix
    manual.py update   copies the screens the manual uses into docs/manual/img and
                       regenerates the appendix

Needs build/manual/params.json (host/param_dump: the parameter table, written by the
same ui::FormatValue the screen uses) and build/screens (make screens). `make manual`,
`make manual-check` and `make manual-update` do both first. Rendering needs the
`markdown` package, check and update need Pillow (pip install markdown pillow).

Writing conventions (docs/manual/README.md, Writing this manual):
    `THRESH`            a word on the screen        -> pixel-font chip
    **K7 SAT**          a panel label (bold capitals) -> yellow sticker
    **PAGE hold**       an encoder gesture          -> black (PAGE) or yellow (VALUE) chip
    `-` `>` `>>` `GO`   the three-turn confirm
    > [!TIP] / [!NOTE] / [!WARNING]   On stage / Note / Can't be undone
    ![alt](img/x.png) then a line in *italics*: a screen figure with its caption
"""
import html
import json
import re
import shutil
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs" / "manual"
IMG = DOCS / "img"
BUILD = ROOT / "build" / "manual"
SCREENS = ROOT / "build" / "screens"
PLAN = ROOT / "docs" / "ux" / "plan"  # mock-ups of pages not built yet
HERE = Path(__file__).resolve().parent
e = html.escape

CHAPTERS = ["01-meet-pollen.md", "02-install.md", "03-first-patch.md", "04-playing.md", "05-pages.md",
            "06-clock.md", "07-glitch.md", "08-presets.md", "09-cv-midi.md", "10-in-a-set.md",
            "11-updating-troubleshooting.md", "12-specifications.md", "13-appendix.md"]

# ---- the parameter table --------------------------------------------------------------------
UNITS = {0: "", 1: "dB", 2: "Hz", 3: "ms", 4: "%", 5: "", 6: "min", 7: "s", 8: "dB/oct", 9: "dB/s",
         10: "BPM", 11: "beats", 12: "V"}
F_KNOB, F_PRESET, F_BAND, F_DETAIL = 1, 8, 64, 512
PAGE_NUM = {"HOME": 1, "MATCH": 2, "CLOCK": 4, "TONE": 5, "COMP": 6, "SAT": 7, "LIMIT": 8,
            "CV": 9, "KNOBS": 10, "PRESETS": 11, "SYSTEM": 12, "DEBUG": 13, "MIDI": 14}
# Which control moves a setting (core/engine_map.h kKnobSlots): the knob, or SHIFT (hold PAGE) + the knob.
KNOB_OF = {("LOW GAIN", 5): "K3", ("MID GAIN", 5): "K4", ("HIGH GAIN", 5): "K5", ("COMP", 10): "K6",
           ("DRIVE", 7): "K7", ("WIDTH", 10): "K8", ("IN TRIM", 12): "ML", ("LIMIT", 8): "MR",
           ("GRID", 4): "⇧K1", ("DECAY", 10): "⇧K2", ("HPF", 5): "⇧K3", ("MID FREQ", 5): "⇧K4",
           ("TILT", 5): "⇧K5", ("BALANCE", 6): "⇧K6", ("MIX", 7): "⇧K7", ("GLT FILTER", 10): "⇧K8"}
BLOCKS = ("TONE", "COMP", "SAT", "LIMIT")


def load_params():
    f = BUILD / "params.json"
    if not f.exists():
        sys.exit(f"{f} is missing: run `make manual` (or make build/manual/params.json)")
    return json.loads(f.read_text())


P = None


def rng(p):
    """A parameter's range as the manual writes it: the screen's own values."""
    if p["enum"]:
        n = p["names"]
        if p["name"] == "GRID":
            return "1/64 … 1 BAR, with T and D"
        return " / ".join(n) if len(n) <= 5 else f"{n[0]} … {n[-1]}"
    u = UNITS[p["unit"]]
    return f"{p['min']} … {p['max']}" + (f" {u}" if u else "")


def page_params(page):
    """The parameters listed on `page`, in VALUE-click order, one per band setting."""
    seen, out = {}, []
    for p in sorted((p for p in P if p["page"] == PAGE_NUM[page]), key=lambda p: (p["order"], p["id"])):
        if p["name"] in seen:
            if p["cc"]:
                seen[p["name"]]["cc"].append(p["cc"])
            continue
        out.append(dict(name=p["name"], rng=rng(p), dflt=p["def"], knob=KNOB_OF.get((p["name"], p["page"]), ""),
                        band=bool(p["flags"] & F_BAND), order=p["order"], preset=bool(p["flags"] & F_PRESET),
                        detail=bool(p["flags"] & F_DETAIL), cc=[p["cc"]] if p["cc"] else []))
        seen[p["name"]] = out[-1]
    return out


# ---- the pages, in ring order: what the quick reference and the checks know about them ------------
def item(name, r, d="", m7=False, order=99.0, detail=False):
    return dict(name=name, rng=r, dflt=d, knob="", band=False, order=order, m7=m7, detail=detail)


def pages():
    def with_items(page, extra=(), patch=None):
        its = page_params(page) + list(extra)
        its.sort(key=lambda x: x["order"])
        for x in its:
            if patch and x["name"] in patch:
                x.update(patch[x["name"]])
        return its

    return [
        dict(name="HOME", tag="HOM", img="home-match.png", what="Tempo, preset, glitch box; METERS, BIG or the targets (MATCH).",
             items=[], enc=[("VALUE", "turn", "view: METERS / BIG / MATCH")]),
        dict(name="MATCH", tag="MAT", img="match-target.png", what="Pick a target (a reference track) and MATCH the knobs to it.",
             items=with_items("MATCH", [item("TARGET", "NONE, then the reference tracks", "NONE", order=-2),
                                        item("MATCH", "three turns", order=-1)])),
        dict(name="CLOCK", tag="CLK", img="clock.png", what="Clock in on SYNC, taps, Clock L out.",
             items=with_items("CLOCK", patch={"DOWNBEAT": dict(dflt="0 (not saved)")})),
        dict(name="TONE", tag="TON", img="eq-targets.png", what="HPF, shelves, mid bell, tilt over the spectrum and the target.",
             items=with_items("TONE"), sound=True, block=True),
        dict(name="COMP", tag="CMP", img="comp.png", what="Three bands, each VCA / FET / OPTO.",
             items=with_items("COMP", [item("BAND", "LO / MD / HI / ALL, for CHAR … MUTE", "MD", order=0.5)]),
             sound=True, block=True),
        dict(name="SAT", tag="SAT", img="sat-tape.png", what="Tape, transformer or tube, 4x oversampled.",
             items=with_items("SAT"), sound=True, block=True),
        dict(name="LIMIT", tag="LIM", img="limit-hist.png", what="Lookahead limiter; CEILING lands on 0 dBFS.",
             items=with_items("LIMIT"), sound=True, block=True),
        dict(name="PRESETS", tag="PRE", img="preset-take.png", what="Load and save the sound and its target.",
             items=[item("SLOT", "F1-F8 factory, U1-U16 user", order=0), item("TAKE", "ALL / SOUND / TARGET", "ALL", order=0.5),
                    item("LOAD", "three turns", order=1),
                    item("SAVE", "three turns, user slots only", order=2)]),
        dict(name="CV", tag="CV", img="cv.png", what="What the six CV outs and Clock R send.",
             items=with_items("CV", [item("OUT", "1 … 6", "1", order=0)],
                              patch={"SOURCE": dict(rng="OFF, GR LO/MD/HI/LIM, DIFF L/M/H, ENV, RANDOM, IN/OUT LVL, BEAT, BAR",
                                                    dflt="GR LO, MD, HI, LIM, ENV, RANDOM (outs 1-6)"),
                                     "POLARITY": dict(dflt="0-5V (out 6 +-5V)")})),
        dict(name="MIDI", tag="MID", img="midi.png", what="CCs, learn and program change on the TRS jack.",
             items=with_items("MIDI", [item("LEARN", "OFF / ON", "OFF", order=1),
                                       item("CLEAR LEARN", "three turns", order=2)])),
        dict(name="KNOBS", tag="KNB", img="knobs.png", what="Every knob's BASE in one place; KNOB POP.",
             items=[item("K1 … K8, ML, MR", "each knob's BASE", order=-1)] + with_items("KNOBS")),
        dict(name="SYSTEM", tag="SYS", img="system.png", what="Bypass, DETAIL, gate, screen, power-up.",
             items=with_items("SYSTEM", [item("INIT ALL", "three turns", order=5.5), item("VERSION", "read only", order=5.6)])),
        dict(name="DEBUG", tag="DBG", img="debug.png", what="CPU per stage, frame time. Only with DEBUG PAGE ON.",
             items=[], enc=[("VALUE", "hold", "clear the peaks")]),
    ]


# ---- notation ----------------------------------------------------------------------------------
_ENC = '<svg viewBox="0 0 24 24" class="ico" aria-hidden="true"><circle cx="12" cy="12" r="8.5" fill="none" stroke="currentColor" stroke-width="2"/>{}</svg>'
ICON = {
    "turn": _ENC.format('<path d="M12 1.5a10.5 10.5 0 0 1 9.6 6.2" fill="none" stroke="currentColor" stroke-width="2"/><path d="M22.6 4.2l-.6 4.4-4.2-1.6z" fill="currentColor"/>'),
    "click": _ENC.format('<circle cx="12" cy="12" r="4" fill="currentColor"/>'),
    "hold": _ENC.format('<circle cx="12" cy="12" r="4" fill="currentColor"/><circle cx="12" cy="12" r="11.3" fill="none" stroke="currentColor" stroke-width="1.2" stroke-dasharray="2 2"/>'),
}


def ges(enc, act):
    return f'<span class="ges {"L" if enc == "PAGE" else "R"}">{ICON[act]}{enc} <span>{act}</span></span>'


THREE = '<span class="three sm"><span>−</span><span>&gt;</span><span>&gt;&gt;</span><span class="go">GO</span></span>'
CALLOUT = {"TIP": ("tip", "On stage"), "NOTE": ("note", "Note"), "WARNING": ("warn", "Can't be undone")}


def slug(text, sep="-"):
    """GitHub's heading anchors: lower case, punctuation dropped, spaces to hyphens."""
    text = re.sub(r"<[^>]+>", "", text).strip().lower()
    text = re.sub(r"[^\w\- ]", "", text)
    return text.replace(" ", sep)


def notation(h):
    """Turns the manual's Markdown conventions into the printed style (outside <pre>)."""
    parts = re.split(r"(<pre>.*?</pre>)", h, flags=re.S)
    for i, s in enumerate(parts):
        if s.startswith("<pre>"):
            continue
        s = re.sub(r"<strong>(PAGE|VALUE) (turn|click|hold)</strong>", lambda m: ges(m[1], m[2]), s)
        s = re.sub(r"<strong>(PAGE|VALUE)</strong>", lambda m: f'<span class="ges {"L" if m[1] == "PAGE" else "R"} bare">{m[1]}</span>', s)
        s = re.sub(r"<strong>([A-Z0-9][A-Z0-9 /·.+&;\-]*)</strong>", r'<span class="stk">\1</span>', s)
        s = re.sub(r"<code>-</code>\s*<code>&gt;</code>\s*<code>&gt;&gt;</code>\s*<code>GO</code>", THREE, s)
        s = re.sub(r"<code>([^<]*)</code>", lambda m: f'<span class="scr">{m[1]}</span>'
                   if re.fullmatch(r"[A-Z0-9 /:%.+\-*>=_#·…&;]+", m[1]) else m[0], s)
        # GitHub alerts
        def alert(m):
            cls, title = CALLOUT[m[1]]
            return f'<aside class="co {cls}"><b>{title}</b><p>{m[2]}</aside>'
        s = re.sub(r"<blockquote>\s*<p>\[!(TIP|NOTE|WARNING)\]\s*(?:<br\s*/?>)?\s*(.*?)</blockquote>", alert, s, flags=re.S)
        # screen figures: an image paragraph, then an italic caption paragraph
        s = re.sub(r'<p><img alt="([^"]*)" src="(img/[^"]+)"\s*/?></p>\s*<p><em>(.*?)</em></p>',
                   r'<figure class="scrn"><img alt="\1" src="\2"><figcaption>\3</figcaption></figure>', s, flags=re.S)
        s = re.sub(r'<p><img alt="([^"]*)" src="(img/[^"]+)"\s*/?></p>',
                   r'<figure class="scrn"><img alt="\1" src="\2"></figure>', s)
        parts[i] = s
    return "".join(parts)


def head(title, extra_css=""):
    css = (HERE / "style.css").read_text()
    return f'''<!DOCTYPE html><html lang="en"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1"><title>{e(title)}</title>
<link rel="preconnect" href="https://fonts.googleapis.com"><link rel="preconnect" href="https://fonts.gstatic.com" crossorigin>
<link href="https://fonts.googleapis.com/css2?family=Atkinson+Hyperlegible:ital,wght@0,400;0,700;1,400&family=Silkscreen&display=swap" rel="stylesheet">
<style>{css}{extra_css}</style></head><body>'''


# ---- the quick reference ---------------------------------------------------------------------------
KNOBS = [("K1", "META 1", "TYPE", "the ten glitch types, then RANDOM · ⇧ GRID"),
         ("K2", "META 2", "VARIATION", "the type's one amount · ⇧ DECAY, then PITCH"),
         ("K3", "LFO RATE", "LOW", "low shelf ±12 dB, centred · ⇧ HPF"),
         ("K4", "L TIME", "MID", "mid bell ±12 dB, centred · ⇧ MID FREQ"),
         ("K5", "R TIME", "HIGH", "high shelf ±12 dB, centred · ⇧ TILT"),
         ("K6", "CUTOFF", "COMP", "0 … 36 dB into all three bands · ⇧ BALANCE"),
         ("K7", "FEEDBACK", "SAT", "DRIVE 0 … 48 dB · ⇧ MIX"),
         ("K8", "MIX", "WIDTH", "0 … 200%, centred · ⇧ the glitch's filter"),
         ("ML", "LFO ADJ", "IN", "silent, −48 … +12 dB, unity at 80% · no CV"),
         ("MR", "DELAY ADJ", "LIMIT", "0 … 30 dB into the limiter · no CV")]
OUTS = [("CV 1", "LFO 1", "GR LO", "gain reduction, low band · any source (CV page)", ""),
        ("CV 2", "LFO 2", "GR MID", "gain reduction, mid band · any source", ""),
        ("CV 3", "LFO 3", "GR HI", "gain reduction, high band · any source", ""),
        ("CV 4", "LFO 4", "GR LIM", "limiter gain reduction · any source", ""),
        ("CV 5", "LFO 5", "ENV", "repeat envelope, 0 … +5 V · any source", ""),
        ("CV 6", "LFO 6", "RANDOM", "new value each glitch, ±5 V · any source", ""),
        ("CL", "L TIME out", "CLOCK OUT", "CLK OUT division, 0 / +5 V", ""),
        ("CR", "R TIME out", "GLITCH GATE", "CLOCK R: glitch, beat, bar or clock", "")]
FLOW = [("IN L/R", None), ("IN", "ML"), ("GATE", ""), ("GLITCH", "K1 K2 FRZ"), ("SAT", "K7"), ("TONE", "K3-K5"),
        ("COMP", "K6"), ("WIDTH", "K8"), ("LIMIT", "MR"), ("OUT L/R", None)]
COLS = [["HOME", "MATCH", "CLOCK"], ["TONE", "COMP", "SAT"], ["LIMIT", "PRESETS", "CV"],
        ["MIDI", "KNOBS", "SYSTEM", "DEBUG"]]


def io_rows(rows):
    out = []
    for r in rows:
        k, stock, label, note = r[:4]
        ms = f' <i class="ms">{r[4]}</i>' if len(r) > 4 and r[4] else ""
        out.append(f'<tr><td class="k">{k}</td><td><span class="stk">{label}</span>{ms}<small>{stock}</small></td><td>{note}</td></tr>')
    return "".join(out)


def flow():
    s = []
    for i, (n, k) in enumerate(FLOW):
        s.append(f'<div class="{"fj" if k is None else "fb"}"><b>{n}</b>{"<small>" + k + "</small>" if k else ""}</div>')
        if i < len(FLOW) - 1:
            s.append('<i class="ar"></i>')
    return '<div class="flow">' + "".join(s) + "</div>"


def enc_box(side, name, sub, rows):
    li = "".join(f'<li>{ICON[a]}<b>{a}</b> {t}</li>' for a, t in rows)
    return f'<div class="ec {side}"><div class="eh"><span class="eb">{side}</span><div><b>{name}</b><small>{sub}</small></div></div><ul>{li}</ul></div>'


def item_rows(its):
    r = []
    for x in its:
        k = f'<b class="kn">{x["knob"]}</b>' if x["knob"] else ""
        cls = " class=m7" if x.get("m7") else (" class=dt" if x.get("detail") else "")
        r.append(f'<tr{cls}><td class="s">{e(x["name"])}{k}</td>'
                 f'<td>{e(x["rng"])}</td><td class="{"d w" if len(str(x["dflt"])) > 14 else "d"}">{e(str(x["dflt"]))}</td></tr>')
    return "".join(r)


def page_card(pg):
    tag = f'<span class="tag{" off" if pg.get("status") else ""}">{pg["tag"]}</span>'
    bd = ('<span class="bd snd">in presets</span>' if pg.get("sound") else "") + \
         (f'<span class="bd m">{pg["status"]}</span>' if pg.get("status") else "")
    encs = list(pg.get("enc", []))
    chips = "".join(f'<div class="pe">{ges(a, b)} {t}</div>' for a, b, t in encs)
    table = f'<table>{item_rows(pg["items"])}</table>' if pg["items"] else ""
    return (f'<section class="pc"><header>{tag}<h4>{pg["name"]}</h4>{bd}</header><p>{e(pg["what"])}</p>{chips}'
            f'<img src="img/{pg["img"]}" alt="{pg["name"]} screen">{table}</section>')


def quick_reference(version):
    by = {p["name"]: p for p in pages()}
    ring = '<div class="ring">' + "".join(f'<span class="tag{" off" if by[n].get("status") else ""}">{by[n]["tag"]}</span>'
                                          for n in by if n != "DEBUG") + '<span class="loop">↺ back to HOM</span></div>'
    side_a = f'''<div class="sheet" id="sheetA"><div class="sh">
<header class="qh"><img src="img/boot.png" alt="POLLEN power-up screen" class="logo"><div><h3>Quick reference · controls and jacks</h3>
<p>Pollen {e(version)} for the dsp.coffee Kali · side A of 2 · the grey word under each label is the stock panel label</p></div></header>
{flow()}
<div class="qa">
<section><h5>Big knobs and their CV jacks</h5><table class="io">{io_rows(KNOBS[:8])}</table>
<p class="nb">A knob <b>adds</b> to its setting's BASE (KNOBS; MATCH sets them). LOW, MID, HIGH and WIDTH are centred: knob in the middle = the BASE. <b>⇧</b> = hold <b>PAGE</b> and turn: the knob's second setting, from where it was, with no jump either way. Turning shows the <b>target</b>: <i>UP</i> / <i>DOWN</i>, <i>MATCH</i>. Each CV jack runs through its knob and drives the first setting.</p>
<h5>Small knobs</h5><table class="io">{io_rows(KNOBS[8:])}</table></section>
<section><h5>Encoders</h5><div class="encs">
{enc_box("L", "PAGE", "left encoder · where you are", [("turn", "next / previous page"), ("hold", "SHIFT (⇧) while down: the knobs' second settings"), ("hold", "⇧ + a PAGE turn: back to HOME")])}
{enc_box("R", "VALUE", "right encoder · what you change", [("turn", "change the value · HOME: view"), ("click", "next item on the page (wraps)"), ("hold", "back to default · DEBUG: clear peaks")])}
</div>
<p class="nb">Choices wrap, numbers stop at their ends. A slow detent is the finest step, a fast turn takes bigger ones.</p>
<h5>Buttons and their gate jacks</h5>
<table class="io"><tr><td class="k">SYNC</td><td><span class="stk">CLOCK / TAP</span><small>SYNC</small></td><td>clock in (PPQN on CLOCK) · the button taps tempo when nothing is patched</td></tr>
<tr><td class="k">FRZ</td><td><span class="stk">GLITCH</span><small>FREEZE</small></td><td>hold: the glitch plays from the next GLT QUANT point until you let go</td></tr></table>
<p class="nb">Button and jack are one input: a press and a gate do the same thing.</p>
<h5>Three turns for anything you can't undo</h5>
<div class="three"><span>−</span><span>&gt;</span><span>&gt;&gt;</span><span class="go">GO</span><em>LOAD · SAVE · MATCH · CLEAR LEARN · INIT ALL</em></div>
<h5>Power-up</h5>
<ul class="pu"><li>Last state returns, audio fades in over 100 ms. Any encoder skips the 3.6 s splash.</li>
<li><b>Hold PAGE while powering up</b>: safe boot from defaults (nothing erased).</li>
<li>SYSTEM → DETAIL ON lists every setting on the pages (·D on side B); OFF, the ones you'd choose live.</li>
<li>Firmware update: RESET + BOOT on the Patch SM, at the back. There is no menu route.</li></ul></section>
<section><h5>Outputs</h5><table class="io">{io_rows(OUTS)}</table>
<h5>Audio</h5>
<table class="io"><tr><td class="k">IN</td><td><span class="stk">IN L · IN R</span></td><td>IN R normalled to IN L: mono in, both sides</td></tr>
<tr><td class="k">OUT</td><td><span class="stk">OUT L · OUT R</span></td><td>after the limiter: peaks at the ceiling, made up to 0 dBFS</td></tr>
<tr><td class="k">MIDI</td><td><span class="stk">TRS</span></td><td>CCs (channel 1: K1-K8 on 21-28, IN 29, LIMIT 30), learn, program change, clock</td></tr></table>
<h5>On the screen</h5>
<ul class="pu"><li><b>Tag filled</b> = block on, <b>outlined</b> = off.</li>
<li><b>Pips</b> top right: the beat in the bar. Outlined = locking.</li>
<li><b>Small square</b> left of the pips: a glitch is playing.</li>
<li>A turned knob shows itself and its target for 1.2 s (KNOB POP).</li></ul>
<img src="img/touch-low.png" alt="Touch view with a target" class="mini"></section></div>
<footer class="qf"><span>every CC: the manual's appendix</span><span>github.com/liamjames/pollen · docs/manual</span></footer>
</div></div>'''
    side_b = f'''<div class="sheet" id="sheetB"><div class="sh">
<header class="qh b"><div><h3>Quick reference · every page</h3>
<p>Pollen {e(version)} · side B of 2 · pages in ring order · <b class="kn">K7</b> moved by a knob, <b class="kn">⇧K5</b> with SHIFT · ·D listed with DETAIL on · <b>bold</b> = default</p></div>{ring}</header>
<div class="ekey"><div class="L"><span class="eb">L</span><b>PAGE</b> {ICON["turn"]}turn: page {ICON["hold"]}hold: SHIFT · ⇧ + turn: HOME</div>
<div class="R"><span class="eb">R</span><b>VALUE</b> {ICON["turn"]}turn: value {ICON["click"]}click: next item {ICON["hold"]}hold: default</div></div>
<div class="qb">{"".join('<div class="col">' + "".join(page_card(by[n]) for n in c) + "</div>" for c in COLS)}</div>
</div></div>'''
    return side_a, side_b


# ---- the appendix ------------------------------------------------------------------------------------
APX_BEGIN, APX_END = "<!-- params:begin (generated by tools/manual/manual.py update) -->", "<!-- params:end -->"


def appendix():
    lines = []
    for pg in pages():
        its = [x for x in pg["items"]]
        if not its:
            continue
        lines += [f"### {pg['name']}", "", "| Item | Range | Default | Knob | CC | Listed | In presets |",
                  "|---|---|---|---|---|---|---|"]
        for x in its:
            pre = "yes" if x.get("preset") else ""
            note = " (v0.5)" if x.get("m7") else ""
            band = " (per band)" if x.get("band") else ""
            cc = ", ".join(str(c) for c in x.get("cc", []))
            shown = "DETAIL" if x.get("detail") else ""
            lines.append(f"| `{x['name']}`{band}{note} | {x['rng']} | {x['dflt']} | {x['knob']} | {cc} | {shown} | {pre} |")
        lines.append("")
    return "\n".join(lines).rstrip() + "\n"


def splice_appendix(text):
    a, b = text.index(APX_BEGIN) + len(APX_BEGIN), text.index(APX_END)
    return text[:a] + "\n\n" + appendix() + "\n" + text[b:]


# ---- check and update ----------------------------------------------------------------------------------
def images_used():
    used = set()
    for c in CHAPTERS + ["README.md"]:
        text = re.sub(r"`[^`]*`", "", (DOCS / c).read_text())  # not the examples in code spans
        used |= set(re.findall(r"\(img/([\w\-.]+\.png)\)", text))
    return used | {pg["img"] for pg in pages()} | {"boot.png", "touch-low.png"}


def source_of(name):
    for d in (SCREENS, PLAN):
        if (d / name).exists():
            return d / name
    return None


def save_small(src, dst):
    """The screen as a palette PNG: the renders are uncompressed, and a screen has a handful of colours."""
    from PIL import Image
    Image.open(src).convert("RGB").quantize(colors=16, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE).save(dst, optimize=True)


def same_pixels(a, b):
    from PIL import Image
    return Image.open(a).convert("RGB").tobytes() == Image.open(b).convert("RGB").tobytes()


def check():
    errors = []
    # screens: every image the manual uses is the current render
    for name in sorted(images_used()):
        src, dst = source_of(name), IMG / name
        if src is None:
            errors.append(f"img/{name}: not drawn by make screens (nor a docs/ux/plan mock-up)")
        elif not dst.exists():
            errors.append(f"img/{name}: missing (make manual-update)")
        elif not same_pixels(src, dst):
            errors.append(f"img/{name}: stale, the screen has changed (make manual-update)")
    for f in sorted(IMG.glob("*.png")):
        if f.name not in images_used():
            errors.append(f"img/{f.name}: not used by the manual (delete it)")
    # page tables: ranges and defaults as the code has them, and every parameter listed
    text = (DOCS / "05-pages.md").read_text()
    sections = re.split(r"^## ", text, flags=re.M)[1:]
    by_name = {}
    for sec in sections:
        title = sec.split("\n", 1)[0]
        for pg in pages():
            if re.search(rf"\b{pg['name']}\b", title):
                by_name[pg["name"]] = sec
    for pg in pages():
        sec = by_name.get(pg["name"])
        if sec is None:
            errors.append(f"05-pages.md: no section for {pg['name']}")
            continue
        rows = {}
        for m in re.finditer(r"^\| `([^`]+)`[^|]*\|([^|]*)\|([^|]*)\|", sec, flags=re.M):
            rows[m[1]] = (m[2].strip(), m[3].strip())
        for x in pg["items"]:
            if x["name"] not in rows:
                errors.append(f"05-pages.md, {pg['name']}: no row for `{x['name']}`")
                continue
            r, d = rows[x["name"]]
            if r != x["rng"]:
                errors.append(f"05-pages.md, {pg['name']} `{x['name']}`: range '{r}', the code says '{x['rng']}'")
            if d != str(x["dflt"]):
                errors.append(f"05-pages.md, {pg['name']} `{x['name']}`: default '{d}', the code says '{x['dflt']}'")
    # every parameter on a page is somewhere in the pages chapter
    listed = {x["name"] for pg in pages() for x in pg["items"]}
    for p in P:
        if p["page"] not in (0,) and p["name"] not in listed and not (p["names"] == ["OFF", "ON"] and p["order"] == 0):
            errors.append(f"parameter {p['name']} (page {p['page']}) isn't in the manual")
    # the appendix
    apx = (DOCS / "13-appendix.md").read_text()
    if splice_appendix(apx) != apx:
        errors.append("13-appendix.md: the parameter tables are stale (make manual-update)")
    for err in errors:
        print("manual:", err)
    print(f"manual: {'FAILED, ' + str(len(errors)) + ' problems' if errors else 'matches the code'}")
    return 1 if errors else 0


def update():
    IMG.mkdir(parents=True, exist_ok=True)
    for name in sorted(images_used()):
        src = source_of(name)
        if src is None:
            print(f"manual: img/{name} has no source")
            continue
        save_small(src, IMG / name)
    f = DOCS / "13-appendix.md"
    f.write_text(splice_appendix(f.read_text()))
    print(f"manual: {len(images_used())} screens copied, appendix regenerated")
    return 0


# ---- build ----------------------------------------------------------------------------------------------------
def version():
    import subprocess
    try:
        d = subprocess.run(["git", "describe", "--tags", "--match", "v*"], cwd=ROOT, capture_output=True, text=True).stdout.strip()
        m = re.match(r"v([\d.]+)(?:-(\d+)-g\w+)?$", d)
        if m:
            return "V" + m[1] + (f"+{m[2]}" if m[2] else "")
    except OSError:
        pass
    return "development build"


def build():
    try:
        import markdown
    except ImportError:
        sys.exit("manual: pip install markdown")
    BUILD.mkdir(parents=True, exist_ok=True)
    if (BUILD / "img").exists():
        shutil.rmtree(BUILD / "img")
    shutil.copytree(IMG, BUILD / "img")
    md = markdown.Markdown(extensions=["tables", "fenced_code", "toc"],
                           extension_configs={"toc": {"slugify": lambda t, s: slug(t)}})
    names = {c: slug(re.search(r"^# (.+)$", (DOCS / c).read_text(), re.M)[1]) for c in CHAPTERS}
    body, toc = [], []
    for c in CHAPTERS:
        src = (DOCS / c).read_text()
        src = re.sub(r"\]\((\d\d-[\w\-]+\.md)#([\w\-]+)\)", r"](#\2)", src)
        src = re.sub(r"\]\((\d\d-[\w\-]+\.md)\)", lambda m: f"](#{names.get(m[1], '')})", src)
        src = re.sub(r"\]\(\.\./([^)]+)\)", r"](https://github.com/liamjames/pollen/blob/main/docs/\1)", src)
        md.reset()
        h = notation(md.convert(src))
        title = re.search(r"^# (.+)$", src, re.M)[1]
        toc.append(f'<li><a href="#{names[c]}">{e(title)}</a></li>')
        body.append(f'<section class="chapter">{h}</section>')
    v = version()
    cover = (f'<section class="cover"><img src="img/boot.png" alt="POLLEN"><h1>Pollen user manual</h1>'
             f'<p>Glitch and mastering firmware for the dsp.coffee Kali · {e(v)}</p><ol class="ctoc">{"".join(toc)}</ol></section>')
    (BUILD / "Pollen-manual.html").write_text(head("Pollen user manual", BOOK_CSS) + '<main class="book">' + cover +
                                               "".join(body) + "</main></body></html>")
    a, b = quick_reference(v)
    (BUILD / "Pollen-quick-reference.html").write_text(
        head("Pollen quick reference", QREF_CSS) + f'<div class="print"><div class="sw">{a}</div><div class="sw">{b}</div></div></body></html>')
    print(f"manual: build/manual/Pollen-manual.html and Pollen-quick-reference.html ({v})")
    return 0


BOOK_CSS = """
.book{max-width:760px;margin:0 auto;padding:24px max(4vw,16px) 64px}
.book h1{font-size:clamp(30px,4vw,42px);margin:1.6em 0 .5em;padding-top:.8em;border-top:6px solid var(--pollen)}
.book h2{font-size:24px;margin:1.6em 0 .4em}
.book h3{font-size:18px}
.book table{border-collapse:collapse;width:100%;font-size:15px;margin:.6em 0 1em;display:block;overflow-x:auto}
.book th{text-align:left;font-size:13.5px;color:var(--grey);border-bottom:1.5px solid var(--ink);padding:6px 8px}
.book td{border-bottom:1px solid var(--line);padding:6px 8px;vertical-align:top}
.book pre{background:var(--alt);padding:12px 14px;border-radius:8px;font-size:14px;line-height:1.35}
.book a{color:inherit;text-decoration-color:var(--pollen);text-decoration-thickness:2px}
.book .scrn img{max-width:520px}
.cover{background:var(--oled);color:#eceef5;border-radius:14px;padding:clamp(20px,5vw,48px);margin-top:12px}
.cover img{width:100%;max-width:520px;image-rendering:pixelated;display:block}
.cover h1{border:0;margin:.6em 0 .2em;padding:0;color:#fff}
.cover p{color:var(--pollen);font-weight:700}
.ctoc{columns:2;gap:28px;padding-left:1.4em;margin:1.2em 0 0}.ctoc a{color:#eceef5;text-decoration:none}.ctoc li{margin:4px 0}
@media(max-width:600px){.ctoc{columns:1}}
@media print{@page{size:A5;margin:13mm 12mm 14mm}body{font-size:9.5pt;background:#fff}.book{max-width:none;padding:0}
.chapter{break-before:page}.book h1{margin-top:0}.scrn,.co,table,pre{break-inside:avoid}.cover{break-after:page}
.book table{display:table;font-size:8.5pt}.book .scrn img{max-width:100%}}
"""
QREF_CSS = ("@page{size:A4 landscape;margin:0}html,body{background:#fff!important;margin:0}.print .sw{width:297mm;min-width:0}"
            ".print .sheet{width:297mm;height:210mm;page-break-after:always;box-shadow:none;border:0;border-radius:0}"
            "@media screen{.print{padding:16px;display:grid;gap:16px;background:#ddd}.print .sw{width:auto;min-width:1000px}}")


def main():
    global P
    cmd = sys.argv[1] if len(sys.argv) > 1 else "build"
    P = load_params()
    sys.exit({"build": build, "check": check, "update": update}[cmd]())


if __name__ == "__main__":
    main()
