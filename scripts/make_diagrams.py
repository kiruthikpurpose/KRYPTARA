#!/usr/bin/env python3
"""Generate the README diagrams as self-contained SVG files in docs/assets/.

Reproducible: `python3 scripts/make_diagrams.py` rewrites every file; `--check` fails if the committed
files differ from what the script would write (so the diagrams cannot drift from this source).
Standard library only.

Design rules, so the images stay clean and legible at the README's column width (about 880 px):
  - 900 px canvases, so GitHub shows them at about 1:1; a 40 px outer margin and an 8 px grid;
  - light, solid background: the same look on light and dark pages;
  - one accent colour per meaning, no decoration, orthogonal arrows only;
  - no text under 13 px (asserted), titles 16 px or more.
Facts shown come from the repository (status words follow docs/validation/validation-gates.md).
"""
import math, os, sys
from xml.sax.saxutils import escape

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "docs", "assets")
FONT = "'Segoe UI', Inter, system-ui, -apple-system, Helvetica, Arial, 'DejaVu Sans', sans-serif"
MONO = "'JetBrains Mono', 'SFMono-Regular', Consolas, Menlo, 'DejaVu Sans Mono', monospace"
BG, BORDER = "#f8fafc", "#dbe3ee"
INK, MUTED, LINE = "#0f172a", "#475569", "#94a3b8"
BLUE, VIOLET, GREEN, AMBER, ROSE, SLATE, CYAN = "#2563eb", "#7c3aed", "#059669", "#d97706", "#e11d48", "#64748b", "#0891b2"
W, M = 900, 40


def tw(s, size, mono=False):
    return len(s) * size * (0.62 if mono else 0.58)


class Svg:
    def __init__(self, h, title):
        self.h, self.title, self.parts = h, title, []

    def add(self, s): self.parts.append(s)

    def text(self, x, y, s, size=14, fill=INK, weight=400, anchor="start", mono=False):
        assert size >= 13, f"text too small: {s!r}"
        fam = MONO if mono else FONT
        self.add(f'<text x="{x}" y="{y}" font-family="{fam}" font-size="{size}" font-weight="{weight}" '
                 f'fill="{fill}" text-anchor="{anchor}">{escape(s)}</text>')

    def head(self, title, sub):
        self.text(M, 56, title, 26, INK, 800)
        self.text(M, 82, sub, 15, MUTED)

    def card(self, x, y, w, h, color, dashed=False, strong=False):
        da = ' stroke-dasharray="6 4"' if dashed else ''
        op = 0.14 if strong else 0.07
        self.add(f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="12" fill="{color}" fill-opacity="{op}" '
                 f'stroke="{color}" stroke-width="{2 if strong else 1.5}"{da}/>')

    def box(self, x, y, w, h, color, title, sub=None, dashed=False, strong=False, mono=False):
        self.card(x, y, w, h, color, dashed, strong)
        cx = x + w / 2
        if sub is None:
            self.text(cx, y + h / 2 + 6, title, 16, INK, 700, "middle", mono)
        else:
            self.text(cx, y + h / 2 - 3, title, 16, INK, 700, "middle", mono)
            self.text(cx, y + h / 2 + 18, sub, 13, MUTED, 400, "middle")

    def pill(self, x, y, color, label, w=None):
        w = w or tw(label, 13) + 28
        self.add(f'<rect x="{x}" y="{y}" width="{w:.0f}" height="28" rx="14" fill="{color}" fill-opacity="0.10" stroke="{color}" stroke-width="1.3"/>')
        self.text(x + w / 2, y + 19, label, 13, color, 700, "middle")
        return w

    def line(self, x1, y1, x2, y2, color=LINE, dash=False, lw=2, arrow=False):
        da = ' stroke-dasharray="6 4"' if dash else ''
        mk = f' marker-end="url(#a_{color[1:]})"' if arrow else ''
        self.add(f'<path d="M{x1},{y1} L{x2},{y2}" fill="none" stroke="{color}" stroke-width="{lw}"{da}{mk}/>')

    def bracket(self, x1, x2, y, color, label, up=False):
        t = -8 if up else 8
        self.add(f'<path d="M{x1},{y+t} L{x1},{y} L{x2},{y} L{x2},{y+t}" fill="none" stroke="{color}" stroke-width="1.8"/>')
        self.text((x1 + x2) / 2, y + (-12 if up else 26), label, 13, color, 700, "middle")

    def render(self):
        cols = [BLUE, VIOLET, GREEN, AMBER, ROSE, SLATE, CYAN, LINE]
        defs = "".join(f'<marker id="a_{c[1:]}" viewBox="0 0 10 10" refX="8.5" refY="5" markerWidth="7" markerHeight="7" '
                       f'orient="auto-start-reverse"><path d="M0,0 L10,5 L0,10 z" fill="{c}"/></marker>' for c in cols)
        return (f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {self.h}" width="{W}" height="{self.h}" role="img" '
                f'aria-label="{escape(self.title)}"><title>{escape(self.title)}</title><defs>{defs}</defs>'
                f'<rect x="0.75" y="0.75" width="{W-1.5}" height="{self.h-1.5}" rx="16" fill="{BG}" stroke="{BORDER}" stroke-width="1.5"/>'
                + "".join(self.parts) + "</svg>\n")


def hero():
    s = Svg(250, "KRYPTARA: a governed-change kernel")
    cx, cy, R = 760, 125, 74
    kinds = [BLUE, BLUE, BLUE, VIOLET, VIOLET, GREEN, GREEN, GREEN]
    pts = [(cx + R * math.cos(math.radians(-90 + i * 45)), cy + R * math.sin(math.radians(-90 + i * 45))) for i in range(8)]
    for (x, y) in pts:
        s.add(f'<line x1="{cx}" y1="{cy}" x2="{x:.1f}" y2="{y:.1f}" stroke="{LINE}" stroke-width="1.5"/>')
    s.add(f'<circle cx="{cx}" cy="{cy}" r="30" fill="#ffffff" stroke="{AMBER}" stroke-width="2.5"/>')
    s.text(cx, cy + 6, "f(S)", 17, INK, 700, "middle", mono=True)
    for (x, y), c in zip(pts, kinds):
        s.add(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="12" fill="#ffffff" stroke="{c}" stroke-width="2.5"/>')
        s.add(f'<circle cx="{x:.1f}" cy="{y:.1f}" r="5" fill="{c}"/>')
    s.text(M, 100, "KRYPTARA", 60, INK, 800)
    s.add(f'<rect x="{M+2}" y="114" width="64" height="5" rx="2.5" fill="{BLUE}"/><rect x="{M+72}" y="114" width="40" height="5" rx="2.5" fill="{VIOLET}"/><rect x="{M+118}" y="114" width="24" height="5" rx="2.5" fill="{GREEN}"/>')
    s.text(M, 154, "A governed-change kernel for devices and artefacts", 19, INK, 600)
    s.text(M, 180, "that outlive their makers, custodians and cryptography.", 19, MUTED, 400)
    x = M
    for label, c in [("Apache-2.0", BLUE), ("C99 · pure step", VIOLET), ("research · pre-Phase-0", AMBER)]:
        x += s.pill(x, 202, c, label) + 10
    return s


def architecture():
    s = Svg(500, "Architecture: host tools, the locked kernel with its waist, providers and ports")
    s.head("Architecture", "Tools above, providers below, one small frozen interface in the middle.")
    X0, X1 = 200, 860
    labels = [(112, 64, "HOST", "tools · formats", BLUE), (232, 96, "LOCKED KERNEL", "L0", AMBER), (386, 64, "PROVIDERS", "and ports", GREEN)]
    for y, h, a, b, c in labels:
        s.text(M, y + h / 2 - 2, a, 13, c, 800); s.text(M, y + h / 2 + 16, b, 13, MUTED)
    # host tools
    for i, (t, sub) in enumerate([("Policy lint", "models/lint.py"), ("Ceremony · simulators", "scripts · simulations"), ("Formats", "CBOR · Merkle proofs")]):
        s.box(X0 + i * 230, 112, 200, 64, BLUE, t, sub)
    s.line(530, 176, 530, 230, LINE, arrow=True); s.text(544, 208, "validated projection", 13, MUTED)
    # kernel
    s.add(f'<rect x="{X0-8}" y="224" width="{X1-X0+16}" height="112" rx="14" fill="{AMBER}" fill-opacity="0.05" stroke="{AMBER}" stroke-width="1.2" stroke-dasharray="6 4"/>')
    s.box(X0, 236, 170, 88, VIOLET, "Admission", "policy8.c")
    s.box(X0 + 196, 236, 268, 88, AMBER, "ac_step(ctx, msg)", "the waist · pure · no I/O", strong=True, mono=True)
    s.box(X0 + 490, 236, 170, 88, VIOLET, "Tiers · chain", "kernel.c")
    s.line(X0 + 170, 280, X0 + 196, 280, LINE, arrow=True); s.line(X0 + 490, 280, X0 + 464, 280, LINE, arrow=True)
    # arrows to providers
    s.line(320, 386, 320, 338, GREEN, arrow=True); s.text(334, 366, "evidence in (pre-verified)", 13, GREEN, 700)
    s.line(660, 338, 660, 386, ROSE, arrow=True, dash=True); s.text(674, 366, "intents out", 13, ROSE, 700)
    for i, (t, sub, c, d) in enumerate([("W2 · Evidence", "LMS · SHA-256 prototypes", GREEN, False), ("W3 · Platform", "not built", ROSE, True), ("Ports · Rust twin", "not built · not run", SLATE, True)]):
        s.box(X0 + i * 230, 386, 200, 64, c, t, sub, dashed=d)
    s.text(X0, 480, "Intents: NV_WRITE_SNAPSHOT · BOOT_IMAGE · REJECT.  Solid = exists in this repository, dashed = not built.", 13, MUTED)
    return s


def step_flow():
    s = Svg(300, "One step with a fixed check order")
    s.head("One step, fixed check order", "Each message passes the same six gates, in this order.")
    steps = [("Initialised?", "genesis done", BLUE), ("Idle?", "no pending ack", BLUE), ("Valid fields", "slots · bounds", BLUE),
             ("Authority", "evidence ⇒ tier", VIOLET), ("Admission", "interval [Lo, U]", VIOLET), ("Apply", "one mutator", GREEN)]
    bw, gap, y0, h = 120, 20, 112, 92
    for i, (t, sub, c) in enumerate(steps):
        x = M + i * (bw + gap)
        s.card(x, y0, bw, h, c)
        s.add(f'<circle cx="{x+bw/2}" cy="{y0+22}" r="12" fill="{c}"/>')
        s.text(x + bw / 2, y0 + 27, str(i + 1), 14, "#ffffff", 800, "middle")
        s.text(x + bw / 2, y0 + 58, t, 15, INK, 700, "middle")
        s.text(x + bw / 2, y0 + 78, sub, 13, MUTED, 400, "middle")
        if i < 5: s.line(x + bw + 3, y0 + h / 2, x + bw + gap - 1, y0 + h / 2, LINE, arrow=True)
    x5 = M + 4 * (bw + gap) + bw
    s.bracket(M, x5, y0 + h + 22, ROSE, "a failed check → one REJECT, nothing changes")
    s.bracket(M + 5 * (bw + gap), M + 5 * (bw + gap) + bw, y0 + h + 22, GREEN, "NV_WRITE_SNAPSHOT")
    s.text(M + 5 * (bw + gap) + bw / 2, y0 + h + 62, "then ac_ack", 13, GREEN, 700, "middle")
    return s


def tiers():
    s = Svg(372, "Tiers: what each tier is safe against and live after")
    s.head("Tiers: who may authorise what", "Terrestrial reference profile, as checked by models/lint.py.")
    cx = [M + 24, 270, 540]
    s.text(cx[0], 126, "TIER", 13, SLATE, 800); s.text(cx[1], 126, "SAFE AGAINST", 13, SLATE, 800); s.text(cx[2], 126, "LIVE AFTER", 13, SLATE, 800)
    rows = [("T0 · HALT", "exempt: stopping is always allowed", "any one key or presence", ROSE),
            ("T1 · OPERATE", "1 compromise", "1 loss", BLUE),
            ("T2 · CONST", "2 compromises", "1 loss", VIOLET),
            ("T2 · RECOVERY", "1 compromise", "any 2 losses, not both hash families", GREEN)]
    for i, (t, a, b, c) in enumerate(rows):
        y = 138 + i * 52
        s.card(M, y, W - 2 * M, 42, c)
        s.text(cx[0], y + 27, t, 16, INK, 800); s.text(cx[1], y + 27, a, 14, INK, 400); s.text(cx[2], y + 27, b, 14, INK, 400)
    s.text(M, 362, "Re-keying lives in exactly one T2 tier per profile (REQ-TIER-02).", 13, MUTED)
    return s


def interval():
    s = Svg(320, "The interval theorem")
    s.head("Interval theorem", "Safe-and-live policies are exactly the monotone tables between Lo and U.")
    y = 130
    s.add(f'<rect x="{M}" y="{y}" width="{W-2*M}" height="44" rx="22" fill="{SLATE}" fill-opacity="0.12"/>')
    s.add(f'<rect x="230" y="{y}" width="440" height="44" rx="22" fill="{GREEN}" fill-opacity="0.16" stroke="{GREEN}" stroke-width="2"/>')
    s.text(450, y + 29, "Lo  ≤  f  ≤  U", 19, INK, 700, "middle", mono=True)
    s.text(135, y + 28, "too weak: not live", 14, ROSE, 700, "middle")
    s.text(765, y + 28, "too strong: unsafe", 14, ROSE, 700, "middle")
    for x, lab in [(230, "Lo"), (670, "U")]:
        s.add(f'<circle cx="{x}" cy="{y+22}" r="8" fill="#ffffff" stroke="{AMBER}" stroke-width="3"/>')
        s.text(x, y + 68, lab, 16, AMBER, 800, "middle", mono=True)
    bw = 260
    for i, (t, sub, c) in enumerate([("Class-count law", "k ≥ t + s + 1", BLUE), ("Admission", "table in [Lo, U], tightening only", VIOLET), ("Recovery is an attack path", "every route is priced", AMBER)]):
        s.box(M + i * (bw + 20), 226, bw, 64, c, t, sub)
    return s


def verification():
    s = Svg(374, "Four artefacts per behaviour")
    s.head("Four artefacts per behaviour", "A behaviour is done only when all four agree.")
    bw, gap, y0, h = 152, 15, 110, 78
    items = [("Prose", "requirements · ADRs", BLUE, False), ("Model", "step_model.py", VIOLET, False), ("C code", "ac_step.c", AMBER, False),
             ("Golden vectors", "750 lines", GREEN, False), ("Rust twin", "not run", SLATE, True)]
    for i, (t, sub, c, d) in enumerate(items):
        s.box(M + i * (bw + gap), y0, bw, h, c, t, sub, dashed=d)
    s.bracket(M, M + 3 * (bw + gap) + bw, y0 + h + 22, GREEN, "all four must agree")
    s.text(M, 268, "CHECKS AROUND THEM", 13, SLATE, 800)
    x = M
    for label, c in [("arch_check R1–R8", BLUE), ("mutation 121/121", VIOLET), ("fuzz · ASan · UBSan", GREEN)]:
        x += s.pill(x, 282, c, label) + 10
    x = M
    for label, c in [("TLA+ · Z3 · exhaustive n ≤ 4", AMBER), ("health check · 14 checks", SLATE)]:
        x += s.pill(x, 322, c, label) + 10
    return s


def roadmap():
    s = Svg(300, "Roadmap to the T0 freeze")
    s.head("Roadmap to the T0 freeze", "Five slices, each with an exit test.")
    items = [("Pure step", "admission · tiers", "chain · snapshots", "DONE (host)", GREEN),
             ("Evidence", "verification layer", "labels · class-dead", "next", AMBER),
             ("Publicity", "catch-up · receipts", "stale-device bound", "planned", SLATE),
             ("Platform", "W3 · journal", "boot recovery", "planned", SLATE),
             ("Ports + proof", "M0+/M33 · Rust twin", "proofs · review", "planned", SLATE)]
    bw, gap = 152, 15
    s.line(M + bw / 2, 118, M + 4 * (bw + gap) + bw / 2, 118, LINE, lw=3)
    s.line(M + bw / 2, 118, M + bw / 2 + 1, 118, GREEN, lw=3)
    for i, (t, a, b, st, c) in enumerate(items):
        x = M + i * (bw + gap); cx = x + bw / 2
        s.add(f'<circle cx="{cx}" cy="118" r="14" fill="{c}" stroke="{BG}" stroke-width="4"/>')
        s.text(cx, 123, str(i + 1), 14, "#ffffff", 800, "middle")
        s.card(x, 148, bw, 120, c, strong=(i == 0))
        s.text(cx, 176, t, 16, INK, 800, "middle")
        s.text(cx, 200, a, 13, MUTED, 400, "middle"); s.text(cx, 218, b, 13, MUTED, 400, "middle")
        s.pill(x + 14, 232, c, st, w=bw - 28)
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
