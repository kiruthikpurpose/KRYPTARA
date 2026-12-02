#!/usr/bin/env python3
"""Generate the README diagrams as self-contained SVG files in docs/assets/.

Reproducible: `python3 scripts/make_diagrams.py` rewrites every file; `--check` fails if the committed
files differ from what the script would write (so the diagrams cannot drift from this source).
Standard library only.

Design rules (so the images stay legible at the README's real column width, about 880 px):
  - every canvas is 900 px wide, so GitHub shows it at about 1:1;
  - no text below 13 px, titles 16 px or more, short labels;
  - solid backgrounds, so a diagram reads on light and dark pages.
Facts shown come from the repository (status words follow docs/validation/validation-gates.md).
"""
import math, os, sys
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs", "assets")
FONT = "'Segoe UI', Inter, system-ui, -apple-system, Helvetica, Arial, 'DejaVu Sans', sans-serif"
MONO = "'JetBrains Mono', 'SFMono-Regular', Consolas, Menlo, 'DejaVu Sans Mono', monospace"
BG0, BG1 = "#0b1020", "#151b33"
CYAN, VIOLET, GREEN, AMBER, ROSE, BLUE, SLATE = "#22d3ee", "#a78bfa", "#34d399", "#fbbf24", "#fb7185", "#60a5fa", "#94a3b8"
INK, MUTED = "#f1f5fb", "#b4bfd6"
W = 900


def tw(s, size, mono=False):
    """Pessimistic text width estimate in px (wide fallback fonts included)."""
    return len(s) * size * (0.62 if mono else 0.58)


class Svg:
    def __init__(self, h, title):
        self.w, self.h, self.title, self.parts = W, h, title, []

    def add(self, s): self.parts.append(s)

    def text(self, x, y, s, size=14, fill=INK, weight=400, anchor="start", mono=False):
        assert size >= 13, f"text too small to read at README width: {s!r}"
        fam = MONO if mono else FONT
        self.add(f'<text x="{x}" y="{y}" font-family="{fam}" font-size="{size}" font-weight="{weight}" '
                 f'fill="{fill}" text-anchor="{anchor}">{escape(s)}</text>')

    def head(self, title, sub):
        self.text(36, 50, title, 26, INK, 800)
        self.text(36, 76, sub, 14, MUTED)

    def card(self, x, y, w, h, color, r=14):
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="{r}" fill="url(#g_{color[1:]})" '
                 f'stroke="{color}" stroke-width="1.8" filter="url(#shadow)"/>')

    def box(self, x, y, w, h, color, title, sub=None, title_size=16, mono_title=False):
        self.card(x, y, w, h, color)
        cx = x + w / 2
        if sub is None:
            self.text(cx, y + h / 2 + title_size * 0.35, title, title_size, INK, 700, "middle", mono_title)
        else:
            ty = y + h / 2 - 3
            self.text(cx, ty, title, title_size, INK, 700, "middle", mono_title)
            self.text(cx, ty + 21, sub, 13, MUTED, 400, "middle")

    def pill(self, x, y, color, label, size=13, w=None):
        w = w or tw(label, size) + 28
        h = size + 15
        self.add(f'<rect x="{x}" y="{y}" width="{w:.0f}" height="{h}" rx="{h/2}" fill="{color}" opacity="0.18"/>')
        self.add(f'<rect x="{x}" y="{y}" width="{w:.0f}" height="{h}" rx="{h/2}" fill="none" stroke="{color}" stroke-width="1.5"/>')
        self.text(x + w / 2, y + h / 2 + size * 0.36, label, size, color, 700, "middle")
        return w

    def arrow(self, x1, y1, x2, y2, color=SLATE, dash=False, lw=2.4):
        da = ' stroke-dasharray="7 5"' if dash else ''
        self.add(f'<path d="M{x1},{y1} L{x2},{y2}" fill="none" stroke="{color}" stroke-width="{lw}"{da} marker-end="url(#arr_{color[1:]})"/>')

    def dots(self):
        self.add(f'<rect width="{W}" height="{self.h}" rx="18" fill="url(#dots)"/>')

    def render(self):
        colors = [CYAN, VIOLET, GREEN, AMBER, ROSE, BLUE, SLATE]
        defs = ['<filter id="shadow" x="-10%" y="-10%" width="120%" height="130%">'
                '<feDropShadow dx="0" dy="3" stdDeviation="4" flood-color="#000" flood-opacity="0.35"/></filter>',
                f'<linearGradient id="bg" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="{BG0}"/><stop offset="1" stop-color="{BG1}"/></linearGradient>',
                '<pattern id="dots" width="30" height="30" patternUnits="userSpaceOnUse"><circle cx="15" cy="15" r="1.1" fill="#ffffff" opacity="0.06"/></pattern>']
        for c in colors:
            defs.append(f'<linearGradient id="g_{c[1:]}" x1="0" y1="0" x2="0" y2="1"><stop offset="0" stop-color="{c}" stop-opacity="0.32"/>'
                        f'<stop offset="1" stop-color="{c}" stop-opacity="0.09"/></linearGradient>')
            defs.append(f'<marker id="arr_{c[1:]}" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="6.5" markerHeight="6.5" '
                        f'orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="{c}"/></marker>')
        head = (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {self.h}" width="{W}" height="{self.h}" role="img" '
                f'aria-label="{escape(self.title)}"><title>{escape(self.title)}</title><defs>{"".join(defs)}</defs>'
                f'<rect width="{W}" height="{self.h}" rx="18" fill="url(#bg)"/>')
        return head + "".join(self.parts) + "</svg>\n"


def hero():
    s = Svg(270, "KRYPTARA: a governed-change kernel")
    s.dots()
    cx, cy, R = 770, 135, 78
    kinds = [CYAN, CYAN, CYAN, VIOLET, VIOLET, GREEN, GREEN, GREEN]
    pts = [(cx + R * math.cos(math.radians(-90 + i * 45)), cy + R * math.sin(math.radians(-90 + i * 45))) for i in range(8)]
    for i, (x, y) in enumerate(pts):
        for j in range(i + 1, 8):
            if (i + j) % 3 == 0:
                s.add(f'<line x1="{x:.1f}" y1="{y:.1f}" x2="{pts[j][0]:.1f}" y2="{pts[j][1]:.1f}" stroke="{SLATE}" stroke-width="1" opacity="0.35"/>')
    s.add(f'<circle cx="{cx}" cy="{cy}" r="32" fill="{BG1}"/><circle cx="{cx}" cy="{cy}" r="32" fill="url(#g_{AMBER[1:]})" stroke="{AMBER}" stroke-width="1.8"/>')
    s.text(cx, cy + 6, "f(S)", 17, INK, 700, "middle", mono=True)
    for (x, y), c in zip(pts, kinds):
        s.add(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="12" fill="{BG1}"/><circle cx="{x:.1f}" cy="{y:.1f}" r="12" fill="{c}" opacity="0.28"/>'
              f'<circle cx="{x:.1f}" cy="{y:.1f}" r="12" fill="none" stroke="{c}" stroke-width="2"/>')
    s.text(40, 98, "KRYPTARA", 64, INK, 800)
    s.add(f'<rect x="42" y="112" width="120" height="5" rx="2.5" fill="{CYAN}"/><rect x="168" y="112" width="56" height="5" rx="2.5" fill="{VIOLET}"/>'
          f'<rect x="230" y="112" width="32" height="5" rx="2.5" fill="{GREEN}"/>')
    s.text(40, 156, "A governed-change kernel for devices and artefacts", 19, INK, 600)
    s.text(40, 182, "that outlive their makers, custodians and cryptography.", 19, INK, 600)
    x = 40
    for label, c in [("Apache-2.0", BLUE), ("C99 · pure step", CYAN), ("research · pre-Phase-0", AMBER)]:
        x += s.pill(x, 208, c, label) + 10
    return s


def architecture():
    s = Svg(610, "Architecture: an hourglass around a frozen waist")
    s.dots(); s.head("Architecture", "Tools above, providers below, one small frozen interface in the middle.")
    s.text(36, 112, "HOST TOOLS", 13, BLUE, 800)
    for i, (t, sub) in enumerate([("Policy lint", "models/lint.py"), ("Ceremony · simulators", "scripts · simulations"), ("Formats", "CBOR · Merkle proofs")]):
        s.box(36 + i * 289, 124, 270, 64, BLUE, t, sub)
    s.add(f'<path d="M36,206 L864,206 L640,274 L260,274 Z" fill="{VIOLET}" opacity="0.14"/>')
    s.text(450, 236, "validated, fixed-size projection", 14, MUTED, 400, "middle")
    s.text(36, 300, "LOCKED KERNEL", 13, AMBER, 800)
    s.card(250, 282, 400, 118, AMBER)
    s.text(450, 316, "THE WAIST", 13, AMBER, 800, "middle")
    s.text(450, 345, "ac_step(ctx, msg)", 20, INK, 700, "middle", mono=True)
    s.text(450, 370, "→ status + intents", 16, INK, 600, "middle", mono=True)
    s.text(450, 392, "pure · no I/O · no allocation · no recursion", 13, MUTED, 400, "middle")
    s.box(36, 312, 190, 58, VIOLET, "Admission", "policy8.c")
    s.box(674, 312, 190, 58, VIOLET, "Tiers · chain · image", "kernel.c")
    s.arrow(226, 341, 250, 341, VIOLET); s.arrow(674, 341, 650, 341, VIOLET)
    s.text(36, 436, "PROVIDERS AND PORTS", 13, GREEN, 800)
    s.add(f'<path d="M250,416 L650,416 L864,450 L36,450 Z" fill="{GREEN}" opacity="0.10"/>')
    s.arrow(250, 480, 340, 403, GREEN)
    s.text(36, 462, "pre-verified evidence in", 13, GREEN, 700, "start")
    s.arrow(560, 403, 450, 478, ROSE, dash=True)
    s.text(545, 450, "intents out", 13, ROSE, 700, "start")
    s.box(36, 480, 270, 64, GREEN, "W2 · Evidence", "LMS · SHA-256 prototypes")
    s.box(315, 480, 270, 64, ROSE, "W3 · Platform", "not built")
    s.box(594, 480, 270, 64, SLATE, "Ports · Rust twin", "not built · not run")
    s.text(450, 580, "Intents: NV_WRITE_SNAPSHOT · BOOT_IMAGE · REJECT", 13, MUTED, 400, "middle")
    return s


def step_flow():
    s = Svg(300, "One step with a fixed check order")
    s.dots(); s.head("One step, fixed check order", "A rejected message leaves the context byte-identical.")
    steps = [("Initialised?", "genesis done", CYAN), ("Idle?", "no pending ack", CYAN), ("Valid fields?", "slots · bounds", CYAN),
             ("Authority", "evidence ⇒ tier", VIOLET), ("Admission", "interval [Lo, U]", VIOLET), ("Apply", "one mutator", GREEN)]
    bw, gap, x0, y0, h = 122, 20, 36, 112, 92
    centers = []
    for i, (t, sub, c) in enumerate(steps):
        x = x0 + i * (bw + gap)
        s.card(x, y0, bw, h, c)
        s.add(f'<circle cx="{x+20}" cy="{y0+20}" r="13" fill="{c}"/>')
        s.text(x + 20, y0 + 25, str(i + 1), 14, BG0, 800, "middle")
        s.text(x + bw / 2, y0 + 56, t, 15, INK, 700, "middle")
        s.text(x + bw / 2, y0 + 77, sub, 13, MUTED, 400, "middle")
        centers.append(x + bw / 2)
        if i < 5: s.arrow(x + bw, y0 + h / 2, x + bw + gap, y0 + h / 2, SLATE, lw=2.2)
    for cx in centers[:5]:
        s.add(f'<line x1="{cx}" y1="{y0+h}" x2="{cx}" y2="236" stroke="{ROSE}" stroke-width="1.8" stroke-dasharray="5 4"/>')
    s.add(f'<line x1="{centers[0]}" y1="236" x2="{centers[4]}" y2="236" stroke="{ROSE}" stroke-width="1.8" stroke-dasharray="5 4"/>')
    s.arrow(centers[5], y0 + h, centers[5], 232, GREEN)
    s.pill(36, 252, ROSE, "any failure → one REJECT, state untouched")
    s.pill(540, 252, GREEN, "NV_WRITE_SNAPSHOT → ac_ack")
    return s


def tiers():
    s = Svg(392, "Tiers and who may authorise what")
    s.dots(); s.head("Tiers: who may authorise what", "Each tier is a monotone table whose claims are lint-checked.")
    rows = [("T0 · HALT", "any single key or presence", ROSE), ("T1 · OPERATE", "1-safe · live after 1 loss", CYAN),
            ("T2 · CONST", "2-safe", VIOLET), ("T2 · RECOVERY", "live after any 2 losses", GREEN)]
    for i, (t, a, c) in enumerate(rows):
        y, inset = 104 + i * 62, i * 26
        s.card(36 + inset, y, 828 - 2 * inset, 52, c)
        s.text(58 + inset, y + 32, t, 17, INK, 800)
        s.text(842 - inset, y + 32, a, 15, c, 700, "end")
    s.text(450, 372, "Re-keying lives in exactly one T2 tier per profile (REQ-TIER-02).", 13, MUTED, 400, "middle")
    return s


def interval():
    s = Svg(320, "The interval theorem")
    s.dots(); s.head("Interval theorem", "Safe-and-live policies are exactly the monotone tables between Lo and U.")
    y = 150
    s.add(f'<rect x="36" y="{y}" width="828" height="46" rx="23" fill="{SLATE}" opacity="0.16"/>')
    s.add(f'<rect x="230" y="{y}" width="440" height="46" rx="23" fill="url(#g_{GREEN[1:]})" stroke="{GREEN}" stroke-width="2"/>')
    s.text(450, y + 30, "Lo  ≤  f  ≤  U", 19, INK, 700, "middle", mono=True)
    s.arrow(60, y - 14, 226, y - 14, ROSE, lw=2); s.text(60, y - 24, "too weak: not live", 13, ROSE, 700)
    s.arrow(840, y - 14, 674, y - 14, ROSE, lw=2); s.text(840, y - 24, "too strong: unsafe", 13, ROSE, 700, "end")
    for x, lab in [(230, "Lo"), (670, "U")]:
        s.add(f'<circle cx="{x}" cy="{y+23}" r="9" fill="{AMBER}" stroke="{BG0}" stroke-width="3"/>')
        s.text(x, y + 72, lab, 17, AMBER, 800, "middle", mono=True)
    s.box(36, 240, 262, 58, CYAN, "Class-count law", "k ≥ t + s + 1")
    s.box(319, 240, 262, 58, VIOLET, "Admission", "table in [Lo, U], tightening")
    s.box(602, 240, 262, 58, AMBER, "Recovery is an attack path", "every route is priced")
    return s


def verification():
    s = Svg(400, "Four artefacts per behaviour")
    s.dots(); s.head("Four artefacts per behaviour", "Done only when prose, model, C code and vectors all agree.")
    s.box(36, 108, 230, 70, BLUE, "Prose", "requirements · ADRs")
    s.box(36, 208, 230, 70, VIOLET, "Independent model", "models/step_model.py")
    s.box(335, 158, 230, 70, AMBER, "C implementation", "src/ac_step.c")
    s.box(634, 108, 230, 70, GREEN, "Golden vectors", "750 lines · tests/vectors")
    s.box(634, 208, 230, 70, ROSE, "Rust twin", "not run")
    s.arrow(266, 143, 335, 183, SLATE); s.arrow(266, 243, 335, 203, SLATE)
    s.arrow(565, 183, 634, 143, SLATE); s.arrow(565, 203, 634, 243, ROSE, dash=True)
    x = 36
    for label, c in [("arch_check R1–R8", CYAN), ("mutation 121/121", VIOLET), ("fuzz · ASan · UBSan", GREEN)]:
        x += s.pill(x, 304, c, label) + 10
    x = 36
    for label, c in [("TLA+ · Z3 · exhaustive n ≤ 4", AMBER), ("health check · 14 checks", BLUE)]:
        x += s.pill(x, 346, c, label) + 10
    return s


def roadmap():
    s = Svg(320, "Roadmap to the T0 freeze")
    s.dots(); s.head("Roadmap to the T0 freeze", "Each slice has an exit test.")
    items = [("Pure step", "admission · tiers", "chain · snapshots", "DONE (host)", GREEN),
             ("Evidence", "verification layer", "labels · class-dead", "next", AMBER),
             ("Publicity", "catch-up · receipts", "stale-device bound", "planned", SLATE),
             ("Platform", "W3 · journal", "boot recovery", "planned", SLATE),
             ("Ports + proof", "M0+/M33 · Rust twin", "proofs · review", "planned", SLATE)]
    bw, gap = 156, 12
    s.add(f'<line x1="36" y1="116" x2="864" y2="116" stroke="{SLATE}" stroke-width="3" opacity="0.4"/>')
    s.add(f'<line x1="36" y1="116" x2="{36 + bw / 2}" y2="116" stroke="{GREEN}" stroke-width="3"/>')
    for i, (t, a, b, st, c) in enumerate(items):
        x = 36 + i * (bw + gap)
        cx = x + bw / 2
        s.add(f'<circle cx="{cx}" cy="116" r="15" fill="{c}" stroke="{BG0}" stroke-width="4"/>')
        s.text(cx, 122, str(i + 1), 14, BG0, 800, "middle")
        s.card(x, 150, bw, 130, c)
        s.text(cx, 180, t, 16, INK, 800, "middle")
        s.text(cx, 206, a, 13, MUTED, 400, "middle"); s.text(cx, 224, b, 13, MUTED, 400, "middle")
        s.pill(x + 14, 242, c, st, 13, w=bw - 28)
    s.text(450, 306, "Then the T0 freeze. Also open: GATE-07 verdict, GATE-08 exhaustive run, silicon, external review.", 13, MUTED, 400, "middle")
    return s


FILES = {"hero.svg": hero, "architecture.svg": architecture, "step-flow.svg": step_flow, "tiers.svg": tiers,
         "verification.svg": verification, "interval.svg": interval, "roadmap.svg": roadmap}


def main():
    check = "--check" in sys.argv
    os.makedirs(OUT, exist_ok=True)
    bad = 0
    for name, fn in FILES.items():
        text = fn().render()
        path = os.path.join(OUT, name)
        if check:
            same = os.path.exists(path) and open(path).read() == text
            print(f"  {'ok  ' if same else 'DIFF'} {name}")
            bad += not same
        else:
            open(path, "w").write(text); print(f"  wrote docs/assets/{name} ({len(text)} B)")
    if check: print(f"diagrams failures={bad}")
    return bad


if __name__ == "__main__":
    sys.exit(1 if main() else 0)
