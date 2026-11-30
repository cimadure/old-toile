# AGENTS.md — Context for AI agents working on Toile

Everything an AI agent needs to work on this codebase without
rediscovering mistakes already made. Read this before touching any file.

---

## Project identity

**Toile** is a lightweight web browser for SliTaz GNU/Linux, replacing
TazWeb starting with SliTaz 6.0. "Toile" = French for "web / canvas".
The SliTaz spider mascot is the logo.

- Philosophy: minimal, single binary, no bloat, comprehensible C, suckless-adjacent
- Command: `toile [URL]`
- Palette accent: `#d45500` (SliTaz orange) — used only for active/focused states
- VCS: **Mercurial** (`hg`), not Git. `hg.slitaz.org` is the upstream.

---

## Stack (locked — do not change)

| Layer      | Choice                  | Notes |
|------------|-------------------------|-------|
| Language   | C99 (`-std=c99`)        | Strict. No GNU extensions. |
| GUI        | GTK 3.24                | `gtk+-3.0` via pkg-config |
| Web engine | WebKitGTK 4.1           | `webkit2gtk-4.1`. **NOT** 4.0 or 6.0. |
| Build      | plain Makefile          | No autotools, cmake, meson |
| Style      | Tabs, K&R braces        | snake_case functions |
| License    | GPL-3.0-or-later        | SPDX header on every .c |

Installed packages (Debian): `libgtk-3-dev libwebkit2gtk-4.1-dev`

---

## Project layout

```
toile/
├── Makefile              plain make
├── config.mk             PREFIX, CFLAGS (includes -DPREFIX="..."), LDFLAGS
├── config.def.h          compile-time defaults — NEVER commit config.h
├── config.h              generated from config.def.h (in .hgignore)
├── DESIGN.md             visual system, palette, 3 interaction principles
├── KEYBINDINGS.md        all shortcuts by category
├── AUDIT.md              speed/UX audit (items 1–10 already landed)
├── TODO.md               punch list of pending perf work (P1–P11, mostly WebKit/Soup config)
├── README                build instructions
├── data/
│   ├── homepage.html     toile://home starting page (features + shortcuts)
│   ├── homepage.fr.html  its French translation: mirror every homepage.html change
│   ├── style.css         chrome layout + accent, colors from the GTK theme
│   ├── toile.svg         spider logo (orange #d45500)
│   └── toile.desktop
├── po/                 gettext: LINGUAS, POTFILES.in, fr.po (make update-pot)
└── src/
    ├── toile.c           main(): gtk_init, bookmarks_init, history_init, window_new
    ├── window.c/.h       ToileWindow struct, toolbar, CSS loading, popovers
    ├── tabs.c/.h         ToileTab struct, GtkNotebook, find bar, signals
    ├── webview.c/.h      WebKitWebView wrapper, toile:// URL handling
    ├── shortcuts.c/.h    all keybindings (on_key_press)
    ├── prefs.c/.h        toilerc parser, prefs_save
    ├── bookmarks.c/.h    flat-file storage, bookmarks_list/add/remove
    ├── history.c/.h      flat-file storage, history_search, autocomplete
    └── downloads.c/.h    download-started hook, panel UI
```

---

## Key structs

### ToileWindow (window.h)
```c
typedef struct _ToileWindow {
    GtkWidget          *window;
    GtkWidget          *notebook;
    GtkWidget          *urlbar;
    GtkWidget          *toolbar;
    GtkWidget          *vbox;           /* main vertical container */
    GtkWidget          *btn_back;
    GtkWidget          *btn_fwd;
    GtkWidget          *btn_reload;
    GtkWidget          *btn_bmarks;     /* ★ button */
    GtkWidget          *popover_bmarks;
    GtkWidget          *downloads_bar;
    GtkEntryCompletion *url_completion;
    ToilePrefs          prefs;
} ToileWindow;
```

### ToileTab (tabs.h)
```c
typedef struct {
    GtkWidget     *container; /* GtkBox: [scroll] + [find_bar] */
    GtkWidget     *scroll;    /* GtkScrolledWindow with WebKitWebView */
    WebKitWebView *wv;
    GtkWidget     *find_bar;
    GtkWidget     *find_entry;
} ToileTab;
```
`container` is what goes into `gtk_notebook_append_page()`. It wraps both
the scrolled webview AND the (hidden by default) find bar.

### ToilePrefs (prefs.h)
```c
typedef struct {
    char *home_url;    /* default: "toile://home" */
    char *search_url;  /* default: "https://duckduckgo.com/?q=" */
    int   win_width;
    int   win_height;
} ToilePrefs;
```
`prefs_save()` writes immediately. An old `theme =` line in toilerc is
ignored silently (the built-in dark/light mode is gone).

---

## CSS / theming

- `data/style.css` is loaded at runtime by `load_css()` in `window.c`.
  Dev path: `./data/style.css`. Installed: `PREFIX/share/toile/style.css`.
- CSS classes applied in C code with `gtk_style_context_add_class()`.
- **Colors come from the GTK theme.** `style.css` shapes the chrome
  (sizes, radius, fonts, motion) and never sets a background or text
  color, so Toile follows any theme, dark or light, on any distro. There
  is no built-in dark/light mode: switch the GTK theme instead.
- Shades derive from the theme with `alpha(currentColor, x)`: 0.08 for
  a hover fill, 0.6 for muted text, 0.12 for separators.
- **Do not use named colors** (`@theme_bg_color`, `@bg_color`...): SliTaz
  themes only define the legacy names, Adwaita the `theme_*` ones, and an
  undefined name voids the whole rule.
- The only hardcoded color is the accent `#d45500`, readable on dark and
  light. Private windows tint the toolbar and tab strip with
  `alpha(#d45500, 0.15)` as a `background-image` over the theme's bar.
- Toolbar and tab buttons use the theme's `-symbolic` icons through
  `window_icon_button(icon, glyph)`, which falls back to the Unicode
  glyph when the icon theme lacks one. The ☰ menu (GtkMenuButton)
  holds Settings, About and Quit. Same look and accent as pli.
- toile:// pages (`PAGE_CSS` in `scheme.c`, `data/homepage*.html`) are
  light by default and switch with `@media (prefers-color-scheme: dark)`,
  which WebKitGTK and Soie take from `gtk-application-prefer-dark-theme`.
- **Hover fix**: GTK3/Adwaita applies `background-image` gradients on
  button hover. Always add `background-image: none; box-shadow: none;`
  to button hover rules, otherwise Adwaita's gradient overwrites our color.

---

## WebKit2GTK 4.1 specific gotchas

### 1. target=_blank / create signal
When WebKit emits `create` (new window request), the returned
`WebKitWebView` MUST be created with `webkit_web_view_new_with_related_view(sibling)`.
Using `webkit_web_view_new()` causes a C++ assertion on WindowFeatures
and segfault on the next click. See `webview_new_related()` in webview.c.

### 2. context-menu signal
The `GdkEvent *event` parameter of the `context-menu` signal is **NULL**
in webkit2gtk >= 2.40 (deprecated). Use `webkit_context_menu_get_event(menu)`
instead. Also: `WebKitHitTestResult *hit` can be NULL — always null-check it.

Previously tried approaches that CRASH:
- `webkit_context_menu_item_new_from_gaction()` with unregistered GSimpleAction → crash
- `gtk_menu_popup_at_pointer()` inside the context-menu signal handler → crash
- Returning TRUE from context-menu while also calling gtk_menu_popup → crash

**Working approach**: append items to WebKit's menu with
`webkit_context_menu_item_new_from_gaction()` using a *properly enabled*
GSimpleAction, return FALSE (let WebKit show its menu). See `on_context_menu()`
in tabs.c. Currently adds "Bookmark This Page".

### 3. notify::uri not reliable
`notify::uri` signal does not fire reliably in webkit2gtk 2.50 when navigating.
Use `load-changed` signal instead with `WebKitLoadEvent` states:
- `WEBKIT_LOAD_STARTED` / `WEBKIT_LOAD_COMMITTED`: update URL bar
- `WEBKIT_LOAD_FINISHED`: update back/fwd sensitivity + add to history

### 4. toile:// URI scheme registration
`webkit_web_context_register_uri_scheme()` is safe when called in
`webview_init()` (before any view exists). Registration on the explicit
`wk_ctx` (created in `webview_init()`) works correctly.
Previous gotcha: registering after the first view was already created/loading
caused race conditions. Registering on the shared context in `webview_init()`
before `window_new()` is the correct pattern.
`toile://home` was previously served via `webkit_web_view_load_html()` as a
workaround; Phase 3 migrates it to the registered scheme handler in `scheme.c`.

### 5. GtkNotebook tab sizing
`gtk_label_set_max_width_chars()` without `gtk_label_set_width_chars()` makes
GTK use 0 as the natural width → label immediately ellipsizes to "...".
Always set BOTH: `width_chars` (natural/minimum) AND `max_width_chars` (cap).

### 6. GTK 3 CSS does NOT support `max-width` / `max-height`
Only `min-width` / `min-height` are accepted. Setting `max-width: 700px` in
`style.css` makes the parser reject the property AND silently abort the
rest of the file load — the warning text gets concatenated into a single
line and looks like a "file not found" error. For GtkEntry, use
`gtk_entry_set_max_width_chars(entry, n)` from C; for arbitrary widgets,
use `gtk_widget_set_size_request()` (note: that sets the *minimum*).
Centering with a max-width: combine `gtk_widget_set_halign(GTK_ALIGN_CENTER)`
with `gtk_box_pack_start(box, w, TRUE, FALSE, 0)` (expand=TRUE, fill=FALSE).

### 7. PREFIX define
`config.mk` passes `-DPREFIX=\"$(PREFIX)\"` to CFLAGS. Files that need the
installed prefix at runtime (webview.c, window.c) use:
```c
#ifndef PREFIX
#define PREFIX "/usr/local"
#endif
```

### 8. Compilation hardening
`config.mk` also passes `-fstack-protector-strong -D_FORTIFY_SOURCE=2
-Wformat -Wformat-security` in CFLAGS and `-Wl,-z,relro,-z,now` in LDFLAGS.
Do not remove these — they are part of the security posture.

---

## Performance patterns already in place

Read `AUDIT.md` for the historical list and `TODO.md` for what's pending.
Key invariants the code now relies on — do not regress them:

### Async I/O via idle queues
- `history_add()` (`history.c`) does NOT touch disk synchronously. It
  pushes a pre-formatted line to `hist_write_queue` (`GQueue`) and schedules
  a one-shot `g_idle_add()` flush. `history_shutdown()` removes the source
  and flushes synchronously so nothing is lost on quit.
- `bookmarks_add()` / `bookmarks_remove()` use the same pattern:
  `bookmarks_schedule_persist()` defers the full-file rewrite to idle.
  `bookmarks_shutdown()` cancels and flushes.
- If you add another disk-writing op on a hot path, follow this pattern.

### Cached lookups
- `find_data_file()` in `webview.c` caches the resolved data dir in a
  `static char *data_dir` after first resolution — `/proc/self/exe` is
  read once per process. `webview_find_data_file()` is the public wrapper
  (used by `load_css()` in `window.c`).
- `load_home()` caches `homepage.html` contents in a `static char *home_html`.
- ToileTab back-pointer: `g_object_set_data(wv, "toile-tab", tab)` is set
  in `tabs_attach_webview()`. Use it in webview signal handlers (e.g.
  `on_title_changed`) for O(1) tab lookup instead of walking notebook pages.

### Popover caching with dirty flags
- `bookmarks_take_changed()` and `history_take_changed()` return-and-clear
  a dirty flag set by `_add` / `_remove` / `_clear`.
- `window_bookmarks_show()` / `window_history_show()`: if the popover
  exists AND `take_changed()` returns FALSE, just call `gtk_popover_popup()`.
  Only rebuild the widget tree when data actually changed.

### URL bar debounce
- `on_urlbar_changed()` in `window.c` only schedules a `g_timeout_add(100ms, ...)`.
  Cancel + restart on each keystroke. Real `history_search` runs in
  `do_urlbar_search()`. Static `urlbar_debounce_id` tracks the source.

### List ops: prepend + reverse, never append
- `g_list_append()` is O(n). Use `g_list_prepend()` in build loops then
  `g_list_reverse()` once at the end. Already applied in `bookmarks_init`,
  `history_search`, `history_recent`.

### WebKit settings currently applied (per view, in `wrap_in_scroll`)
- `enable_javascript = TRUE`
- `enable_page_cache = TRUE`
- `enable_media = FALSE`              (skip media engine init)
- `enable_webaudio = FALSE`           (skip audio engine init)
- `enable_smooth_scrolling = FALSE`   (lower paint overhead)
- `cache_model = WEB_BROWSER`         (set on context, ~75 MB disk cache)

`TODO.md` P1/P5 plan to move these to a single shared `WebKitSettings` on
an explicit `WebKitWebContext`. Don't add new per-view setters here — add
them via `webview_init()` instead when that lands.

---

## File storage locations

| File | Location | Format |
|------|----------|--------|
| bookmarks | `~/.config/toile/bookmarks` | `URL\tTitle\n` |
| history | `~/.config/toile/history` | `TIMESTAMP\tURL\tTitle\n` |
| config | `~/.config/toile/toilerc` | `key = value\n`, `#` comments |
| downloads | `~/Downloads/` | auto-created |

---

## Build system

```bash
make          # builds ./toile; creates config.h if absent
make run      # build + launch
make install  # installs to $(PREFIX)/bin, share/toile/
make clean    # removes *.o, toile, config.h
```

**config.h** is generated from `config.def.h` only when it doesn't exist.
It is in `.hgignore`. After changing `config.def.h`, run `make clean && make`
to force regeneration. Do NOT commit `config.h`.

**Version**: one place, `VERSION` in `config.mk`. It reaches `toile -V`,
`--help`, toile://about (`-DVERSION`) and the home pages, whose
`v@VERSION@` is replaced when the page is loaded (uri.c). Never write a
version number by hand anywhere else.

**Release X.Y**:

1. `VERSION = X.Y` in `config.mk`, commit "Version X.Y", `hg tag X.Y`,
   push (after pankso's go).
2. In the wok (`x86_64/wok/toile/receipt`): `VERSION="X.Y"`, cook in
   chroot on both arches, commit "toile: update to X.Y", push.
3. If the release changes what lab.slitaz.org/toile says (version,
   sizes, features): update `repos/lab/web/toile/index.html`.

**prefs_save()** only writes `home_url` to toilerc if it differs from the
compile-time `HOME_URL` default — avoids persisting stale defaults across
version updates.

---

## Keybindings (complete list)

| Keys | Action |
|------|--------|
| Ctrl+T | New tab |
| Ctrl+W | Close tab (last tab = close window) |
| Ctrl+Tab | Next tab |
| Ctrl+Shift+Tab | Previous tab |
| Ctrl+L | Focus URL bar, select all |
| Ctrl+Left | Back |
| Ctrl+Right | Forward |
| Ctrl+R / F5 | Reload |
| Ctrl+D | Bookmark current page |
| Ctrl+B | Toggle bookmarks popover |
| Ctrl+H | Toggle history popover |
| Ctrl+J | Toggle downloads panel |
| Ctrl+F | Show find bar |
| Ctrl+G | Find next |
| Ctrl+Shift+G | Find previous |
| Escape | Close find bar |
| Ctrl+= / Ctrl++ | Zoom in (max 3.0) |
| Ctrl+- | Zoom out (min 0.5) |
| Ctrl+wheel | Zoom in / out (`scroll-event` on the view, before the engine) |
| Ctrl+0 | Reset zoom |
| Ctrl+Q | Quit: `window_quit()` closes every window |
| F11 | Toggle fullscreen |
| Ctrl+Shift+N | New private window (Phase 3) |

---

## Mercurial workflow

```bash
hg status          # see changes
hg diff            # see diffs
hg add <files>     # stage new files
hg commit -m "msg" # atomic commit per feature
hg log --template "{rev}: {desc|firstline}\n"
hg update -r <rev> # go to revision
hg revert --all -r <rev>  # revert working copy
```

Commit messages use the pattern: `Add/Fix/Update <feature>: <detail>`

Current revision: **28** (Phase 2 complete + perf audit done)

---

## Phase history

| Phase | What | Revisions |
|-------|------|-----------|
| 1 | Bootstrap: GTK window, WebKitWebView, tabs, urlbar, shortcuts, prefs | 0–5 |
| 1.5 | Visual design: dark theme, CSS, terracotta palette, toile://home | 6–14 |
| 2 | Bookmarks, history+autocomplete, downloads, find-in-page, zoom, light theme | 15–21 |
| 2+ | Homepage (toile://home), bookmark from right-click, path/URL fixes | 22–25 |
| 2++ | F11 fullscreen, favicon tabs, smart URL/search, bug fixes, perf audit | 26–28 |
| 3 | toile:// scheme, private mode, cookie policy, adblock | 29–34 |
| — | 1.0 polish: toolbar centering, cosmetic fixes, docs | 35+ |

---

## What NOT to do

- **Do not** use `webkit_web_view_new()` in the `create` signal handler.
  Always use `webkit_web_view_new_with_related_view(sibling)`.
- **Do not** call `gtk_menu_popup*()` inside a WebKit signal handler.
- **Do not** rely on `notify::uri` — use `load-changed`.
- **Do not** use `webkit_web_context_register_uri_scheme()` before window
  creation — timing issues make it unreliable.
- **Do not** commit `config.h`.
- **Do not** use Git (`git`). This repo uses Mercurial (`hg`).
- **Do not** set `background-image` or `box-shadow` on buttons without
  explicitly resetting them in hover states — Adwaita overrides our colors.
- **Do not** hardcode a background or text color in `data/style.css`:
  it breaks the other half of the themes. Use `alpha(currentColor, x)`.
- **Do not** use `max_width_chars` on GtkLabel without also setting
  `width_chars` — the label will have 0 natural width and show only "...".
- **Do not** use `max-width` / `max-height` in `data/style.css` — GTK 3 CSS
  silently rejects them and aborts the rest of the file. Use
  `gtk_entry_set_max_width_chars()` / `gtk_widget_set_size_request()` from C.
- **Do not** synchronously write to disk in any per-navigation or per-keystroke
  path. Buffer + `g_idle_add()` flush, sync flush in `_shutdown()`. See the
  patterns in `history.c` / `bookmarks.c`.
- **Do not** add a per-view `webkit_settings_set_*` call without checking
  `TODO.md` P5 — the plan is to consolidate onto a shared settings object.

---

## Phase 3 — complete

Toile:// URI scheme, private mode, cookie policy, adblock — all shipped.
See `PHASE3.md` for the full spec.

## Phase 4 — TazPanel integration (future)

## Out of scope

- TazPanel integration (Phase 4)
- Reader mode (skipped)
- Sync, accounts, extensions
- SliTaz `.tazpkg` packaging
