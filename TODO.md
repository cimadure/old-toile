# TODO.md — Page-load speed audit

> Updated: 2026-05-11
> Status: P1, P2, P5, P10, M4, M5, M6 ✓ done. Nothing urgent remains.

## Status

| Item | Status | Note |
|------|--------|------|
| P1 — Shared WebKitWebContext | ✓ Done | `webview_init()` in `webview.c` |
| P2 — Persistent cookie jar | ✓ Done | `cookies.sqlite` in `~/.local/share/toile` |
| P5 — Shared settings object | ✓ Done | `static WebKitSettings *wk_settings` |
| P10 — Trim history to 1000 | ✓ Done | `HISTORY_MAX` 5000 → 1000 |
| M6 — LTO in config.mk | ✓ Done | `-flto` in CFLAGS + LDFLAGS |
| M4 — Throttle downloads | ✓ Done | ≥1% fraction gate in `on_received_data` |
| M5 — Defer prefs_save | ✓ Done | 200 ms debounce via `prefs_schedule_save()` |

## Discarded

| Item | Reason |
|------|--------|
| P3 — DNS prefetching | API deprecated in webkit2gtk-4.1 build (per Claude's commit note) |
| P4 — HW accel ALWAYS | Hurts on old hardware (SliTaz target). `ON_DEMAND` is the right default. |
| P6 — Pre-warm network process | `webkit_web_context_prefetch_dns()` availability uncertain, `prefs` not loaded at call time, gain ~100 ms on first nav only |
| P7 — Lazy-load background tabs | Not useful: `on_create` already gets URL from WebKit, only `Ctrl+T` loads homepage (expected) |
| P8 — Compress URL bar search | Already solved by debounce + max 8 results |
| P9 — Session restore | Feature, not a perf optimisation |
| P11 — clean_uri allocation | Negligible |

## Remaining

Only **one** optional item left, with a real trade-off:

### [Optional] — Shared secondary process model

**File:** `src/webview.c` (inside `webview_init`)
**What:**
```c
webkit_web_context_set_process_model(ctx,
    WEBKIT_PROCESS_MODEL_SHARED_SECONDARY_PROCESS);
```
**Pro:** Less memory with many tabs (one network process vs one-per-tab).
**Con:** A crash in one tab takes down all tabs. For a single-window browser
on constrained hardware this is acceptable.
**Action:** Test on real SliTaz hardware, then add. Not safe to blindly flip
on a modern desktop.

---

**Bottom line:** All measurable perf work is done. What remains is WebKit
internals that Toile can't control from the app layer. The next real gains
would come from adblock (fewer requests) or a faster WebKit port.
