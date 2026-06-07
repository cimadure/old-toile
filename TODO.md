# TODO.md — Toile project status

> Updated: 2026-06-04

---

## Project status

Toile 1.0 — Phase 3 complete. All audit items fixed.

See `hg log` for full commit history (rev 35–47).

---

## Completed (Phase 3)

| Feature | Status |
|---------|--------|
| toile:// URI scheme (home, about, admin, bookmarks, history, downloads, blocklist) | ✓ |
| Cookie policy management (all / same-origin / none) | ✓ |
| Private/ephemeral mode (Ctrl+Shift+N) | ✓ |
| Adblock — simple domain blocklist | ✓ |
| toile://admin configuration UI | ✓ |
| toile://downloads page | ✓ |

## Completed (perf & audit)

| Item | What |
|------|------|
| Shared WebKitWebContext | `webview_init()` in `webview.c` |
| Persistent cookie jar | `cookies.sqlite` in `~/.local/share/toile` |
| Shared settings object | `static WebKitSettings *wk_settings` |
| Trim history to 1000 | `HISTORY_MAX` 5000 → 1000 |
| LTO in config.mk | `-flto` in CFLAGS + LDFLAGS |
| Throttle downloads | ≥1% fraction gate |
| Defer prefs_save | 200 ms debounce |
| Async I/O | history_clear, adblock persist, history_add, bookmarks — all deferred |
| Memory safety | Use-after-free in favicon handler fixed, download list fixed |
| GTK correctness | Popover labels, widget lifecycle, multi-window prefs |
| UX | Context menu (crash fix + custom items), private mode styling, toolbar/tab height |
| CSD titlebar (2026-06-04) | Toolbar promoted to `GtkHeaderBar` set as window titlebar; single bar with min/maximize/close forced right. X11 + Wayland. See `window.c` `build_toolbar`/`window_build` + `headerbar.toile-toolbar` CSS |

## Discarded

| Item | Reason |
|------|--------|
| DNS prefetching | API deprecated in webkit2gtk-4.1 |
| HW accel ALWAYS | Hurts on old hardware (SliTaz target) |
| Pre-warm network process | Low gain (~100 ms), complexity |
| Lazy-load background tabs | Not useful for expected use pattern |
| Session restore | Feature, not perf optimisation |
| compress_uri allocation | Negligible |

## Remaining (optional)

### Shared secondary process model

**File:** `src/webview.c` (`webview_init`)
```c
webkit_web_context_set_process_model(ctx,
    WEBKIT_PROCESS_MODEL_SHARED_SECONDARY_PROCESS);
```
**Pro:** Less memory with many tabs (one network process vs one-per-tab).
**Con:** A crash in one tab takes down all tabs. Acceptable on constrained HW.
**Action:** Test on real SliTaz hardware before enabling.

---

## SliTaz 6.0 packaging (target distro — NOT 5.1)

Toile targets the **SliTaz 6.0** stack, not the current 5.x wok (whose base is
too old: glib 2.43, gtk+3 3.14, pango 1.36, libsoup 2.48, libwebkit 1.8.3 =
WebKit**1**, incompatible). Toile only needs `gtk+-3.0` + `webkit2gtk-4.1`
(libsoup3). Wok build tools are fine (cmake 4.3, ninja 1.11, ruby 2.7, gperf,
icu 70, brotli).

To build on 6.0, the core must be modern and WebKitGTK packaged:

| Step | Package | Action |
|------|---------|--------|
| 1 | `glib` | bump 2.43 → ≥ 2.70 (large ripple) |
| 2 | `pango` / `harfbuzz` | pango → ≥ 1.44, harfbuzz → ≥ 3.x |
| 3 | `gtk+3` | bump 3.14 → 3.24 |
| 4 | `libpsl` | **create** (absent; required by soup3) |
| 5 | `libsoup` | package **3.x** (`libsoup-3.0`) alongside soup2 |
| 6 | `webkit2gtk` | **create**, GTK3 port series 2.4x (last to ship the 4.1 API). CMake: `-DPORT=GTK -DUSE_SOUP2=OFF -DENABLE_VIDEO=OFF -DENABLE_WEB_AUDIO=OFF` |

No GStreamer needed (media/webaudio disabled at runtime). `libwpe`/
`wpebackend-fdo` are WPE-port only — not required. **Do not** target old
WebKitGTK 2.4.11 (2016) to match the old base: security hole + missing APIs
(`webkit_web_context_new_ephemeral`, `prefetch_dns`, cache model).
SliTaz receipts not yet written.

---

**Bottom line:** All measurable perf and correctness work is done. Next real
gains would come from adblock (fewer requests) or a faster WebKit port.
Distro work: package the SliTaz 6.0 dep chain above before Toile can ship.
