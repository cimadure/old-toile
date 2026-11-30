# Toile Visual Design System

## Colors

Toile takes its colors from the GTK theme: SliTaz-Dark, SliTaz-Light,
Adwaita or any other, on SliTaz or on another distro. There is no
built-in dark/light mode; the user picks a GTK theme and Toile blends in.

| Role             | Value                       | Usage                                |
|------------------|-----------------------------|--------------------------------------|
| Background, text | from the theme              | Everything not listed below          |
| Hover fill       | `alpha(currentColor, 0.08)` | Buttons, tabs, list rows             |
| Muted text       | `alpha(currentColor, 0.6)`  | Inactive tabs, URLs, find count      |
| Separator        | `alpha(currentColor, 0.12)` | Tab strip, find and downloads bars   |
| Accent           | `#d45500`                   | Active tab underline, focus ring, hovered close button and scrollbar |
| Private tint     | `alpha(#d45500, 0.15)`      | Toolbar and tab strip of private windows |

Deriving shades from `currentColor` keeps them right on dark and light
themes alike. SliTaz orange is the only hardcoded color: it reads well
on both.

toile:// pages carry their own palette, light by default and dark under
`prefers-color-scheme: dark`, so they match the GTK theme too.

## Typography

- **UI chrome** — system sans-serif, DejaVu Sans fallback, 13 px
- **URL bar** — Fira Code → JetBrains Mono → DejaVu Sans Mono → monospace, 14 px  
  Monospace makes URLs scannable: path segments and ports align visually.
- **Tab labels** — 12 px, same sans stack, slightly muted when inactive

## Components

**Toolbar** - the GTK theme's headerbar, holding the navigation
buttons and the URL bar. No color of its own.

**Toolbar buttons** - the theme's symbolic icons (back, forward,
reload, bookmarks, private window, ☰ menu), 32×32 px minimum, flat:
transparent at rest, hover fill on hover, faded when disabled. A
Unicode glyph (← → ↻ ★ ◌ ☰) stands in when the icon theme lacks one.
Every tooltip ends with its shortcut in parentheses.

**Menu (☰)** - Settings (toile://admin), About (toile://about), Quit
(Ctrl+Q). Shared with pli.

**URL bar** - 32 px height, 8 px radius, the theme's entry with an
accent border on focus. Monospace font.

**Tabs** - Pill shape (6 px radius top corners). Inactive labels are
muted; the active tab gets a 2 px accent bottom line. Close button (×)
is invisible at rest and fades in on tab hover - space is always
reserved so layout is stable.

**Scrollbars** - 8 px, no track, slider in a faint shade of the text
color that turns accent orange on hover.

## Three Interaction Principles

**Reveal on hover** — Secondary controls (tab close button) are hidden
at rest and revealed only when the user is near them. Reduces visual
noise without removing functionality.

**Accent for action only** — The SliTaz orange `#d45500` appears only
where it signals something actionable or currently active: the active
tab underline, the focus ring, the hovered close button and scrollbar,
and the tint marking a private window. It is
never used decoratively.

**Subtle motion** — All transitions run at 150 ms (UI chrome) or 100 ms
(small controls). Fast enough to feel instant, slow enough to be
perceived as intentional. No bounce, no spring — linear ease only.
