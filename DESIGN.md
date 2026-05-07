# Toile Visual Design System

## Palette

| Role             | Hex       | Usage                                      |
|------------------|-----------|--------------------------------------------|
| Base             | `#0a0a0a` | Window background, content chrome          |
| Surface          | `#161616` | Toolbar, active tab, elevated elements     |
| Border           | `#2a2a2a` | Separators, subtle dividers, scrollbar     |
| Text primary     | `#e8e8e8` | Active tab label, URL, body text           |
| Text muted       | `#888888` | Inactive tabs, placeholder, icons at rest  |
| Accent           | `#d45500` | Active tab underline, focus ring, hover ×  |
| Accent hover     | `#ff6a14` | Accent on interactive hover                |
| Success          | `#00e896` | TLS/HTTPS lock indicator (future)          |

The near-black base uses a very slight warm tint to avoid the sterile
coldness of pure black, while keeping contrast high.

## Typography

- **UI chrome** — system sans-serif, DejaVu Sans fallback, 13 px
- **URL bar** — Fira Code → JetBrains Mono → DejaVu Sans Mono → monospace, 14 px  
  Monospace makes URLs scannable: path segments and ports align visually.
- **Tab labels** — 12 px, same sans stack, slightly muted when inactive

## Components

**Toolbar** — `#161616` surface with a 1 px `#2a2a2a` bottom border.
No gradient, no shadow. The elevation is implied by color alone.

**Navigation buttons** — Unicode glyphs (← → ↻), 32×32 px minimum,
transparent background at rest, `#2a2a2a` fill on hover, `#333333` when
disabled. No icon-theme dependency; renders identically on any system.

**URL bar** — 32 px height, 8 px radius, 1 px transparent border at rest
that transitions to accent on focus. Monospace font. Selection uses
accent orange on dark text, so selected text remains legible.

**Tabs** — Pill shape (6 px radius top corners), 6 px × 14 px padding.
Active tab: `#161616` fill + 2 px accent bottom line. Close button (×)
is invisible at rest and fades in on tab hover — space is always
reserved so layout is stable.

**Scrollbars** — 6 px wide, no track background, slider fades from
`#2a2a2a` to accent orange on hover. Non-intrusive in dark content.

## Three Interaction Principles

**Reveal on hover** — Secondary controls (tab close button) are hidden
at rest and revealed only when the user is near them. Reduces visual
noise without removing functionality.

**Accent for action only** — The SliTaz orange `#d45500` appears only
where it signals something actionable or currently active: the active
tab underline, the URL bar focus ring, the hovered close button. It is
never used decoratively.

**Subtle motion** — All transitions run at 150 ms (UI chrome) or 100 ms
(small controls). Fast enough to feel instant, slow enough to be
perceived as intentional. No bounce, no spring — linear ease only.
