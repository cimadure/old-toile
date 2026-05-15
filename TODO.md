# TODO.md — Toile project status

> Updated: 2026-05-15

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

**Bottom line:** All measurable perf and correctness work is done. Next real
gains would come from adblock (fewer requests) or a faster WebKit port.
