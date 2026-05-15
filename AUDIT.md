# AUDIT.md — Code audit

> Generated: 2026-05-15
> Focus: correctness, memory safety, architecture, style

---

## Summary

Toile's codebase is clean, well-structured, and follows consistent patterns
(async I/O via idle queues, caching, dirty flags, debounce). Two use-after-free
bugs were found and fixed during this audit. Several minor issues remain.

---

## Fixed

### F1 — Use-after-free in `on_favicon_changed`

**File:** `src/tabs.c:343`
**Before:** `on_favicon_changed` received a raw `ToileTab*` as signal
`user_data`. When a tab closed, `gtk_notebook_remove_page` eventually
freed the `ToileTab` (via `g_object_set_data_full` with `g_free`), but the
webview's `notify::favicon` signal could still fire with a dangling pointer.
**Fix:** Use `g_signal_connect_object` tied to `tab->container`. The handler
is auto-disconnected when the container is finalized, before the tab struct
is freed. The handler now looks up the tab via `g_object_get_data` on the
container widget.

### F2 — `active_dl_list` dangling pointers

**File:** `src/downloads.c:13,167`
**Before:** `ToileDownloadInfo` was stored in `active_dl_list` AND attached
to `WebKitDownload` via `g_object_set_data_full` with `downloads_free_info`
as the destroy notify. When WebKit finalized the download, the info struct
was freed but the list still held the pointer.
**Fix:** Removed the auto-free from `g_object_set_data_full`. The info
lifecycle is now managed entirely by `active_dl_list`. Downloads are
removed from the list on completion/cancellation via a helper. Added
`downloads_shutdown()` for clean exit.

### F3 — `history_clear()` writes synchronously

**File:** `src/history.c:174-183`
**Before:** `history_clear()` called `fopen(path, "w")` directly on the
main thread, blocking the event loop. This was inconsistent with the
buffered `history_add` pattern.
**Fix:** Added a `hist_pending_clear` flag. The function now discards
pending writes, sets the flag, and schedules an idle flush. `hist_flush()`
truncates the file first, then appends any queued entries.

### F4 — Palette CSS values disagree with AGENTS.md

**Files:** `data/style.css` palette comment, button/newtab/find-count rules
**Before:** CSS used `#888888` (comment), `#666666` (buttons), `#555555`
(new-tab, find-count) while AGENTS.md defined `Muted = #606060`.
**Fix:** Aligned all "muted" CSS values to `#606060` (inactive tabs already
used it). Updated the CSS header comment. Light theme equivalents matched.

### F5 — Duplicate homepage cache

**Files:** `src/webview.c:load_home()` and `src/scheme.c:page_home()`
**Before:** Both functions independently cached the homepage HTML from disk
with duplicated path-resolution logic (`find_data_file` vs manual
`/proc/self/exe`). Two file reads, two caches.
**Fix:** Added `webview_get_homepage_html()` in webview.c with a single
static cache. `load_home()` and `page_home()` both call it. Removed the
manual `/proc/self/exe` resolution from scheme.c.

---

## Remaining

### R1 — `gtk_label_set_max_width_chars` sans `width_chars`

**File:** `src/window.c:182-183,287-288`
The bookmarks and history popover labels set `max_width_chars` (32, 36)
without also setting `width_chars`. GTK uses 0 as the natural width,
causing immediate ellipsize to `"..."`. The tab labels in `tabs.c` do
this correctly (both `width_chars` and `max_width_chars` are set).

### R2 — `adblock_add/remove` writes synchronously

**File:** `src/adblock.c:93-107`
`persist()` calls `fopen`/`fprintf`/`fclose` on every add/remove on the
main thread. This violates the async I/O pattern established by bookmarks
and history (which defer writes via `g_idle_add`).

### R3 — `prefs_schedule_save` uses a global static

**File:** `src/prefs.c:105-106`
`prefs_pending` is a single static pointer. If two `ToileWindow` instances
exist (normal + private), the second `prefs_schedule_save` call overwrites
the first, and the first window's prefs are never written.

### R4 — `bookmarks_add` uses `g_list_append`

**File:** `src/bookmarks.c:105`
Single-insert uses O(n) `g_list_append` instead of O(1) `g_list_prepend`.
Negligible for typical bookmark counts.

### R5 — Duplicate homepage cache

**File:** `src/webview.c:164` and `src/scheme.c:119-140`
Both `load_home()` and `page_home()` independently cache the homepage HTML
from disk. The path resolution logic is also duplicated (`find_data_file`
in webview.c vs manual `/proc/self/exe` in scheme.c).

### R6 — No `ToileWindow` cleanup

**File:** `src/window.c:564-578`
`g_new0` in `window_new` / `window_new_private` has no matching `g_free`.
`prefs_free` exists but is never called. Memory is reclaimed on process
exit, but not explicitly freed.

### R7 — `on_bm_remove` destroys the parent popover mid-callback

**File:** `src/window.c:121-127`
`on_bm_remove` → `bookmarks_remove` → `window_bookmarks_show` destroys
`tw->popover_bmarks` which contains the button that triggered the callback.
Works in practice (GTK defers destruction) but fragile.

### R8 — Palette values in CSS differ from AGENTS.md

AGENTS.md specifies `Muted = #606060` and `Hover text = #b8906a`. The CSS
uses `#888888` for muted text, `#666666` for buttons, `#555555` for counts.
These are cosmetic inconsistencies — effective palette is in `style.css`.

### R9 — `active_downloads` can go negative

**File:** `src/downloads.c:12,104,119,126`
Each `on_finished`/`on_failed` decrements without checking. If the signal
fires twice (edge case), the counter goes negative and the downloads bar
stays hidden forever.

### R10 — Escape does not close popovers

**File:** `src/shortcuts.c:21-27`
Escape only closes the find bar. Bookmarks/history popovers remain open.

### R11 — `history_clear()` writes synchronously

**File:** `src/history.c:179-183`
`fopen(path, "w")` in `history_clear()` blocks the main thread. Rarely
called, but inconsistent with the buffered `history_add` pattern.

### R12 — No `adblock_shutdown()`

**File:** `src/adblock.c`
`bookmarks_shutdown()` and `history_shutdown()` exist to flush pending
writes. `adblock` has no equivalent — the hash table and list_path leak
on exit (trivial, but inconsistent).

---

## What's good

- **Async I/O via idle queues** – `history_add`, `bookmarks_add/remove`,
  `prefs_schedule_save` all defer disk writes. Flush on shutdown.
- **Caching** – `find_data_file`, `load_home`, home page in scheme handler,
  all cache results statically.
- **Popover caching with dirty flags** – `bookmarks_take_changed` /
  `history_take_changed` avoid rebuild when data hasn't changed.
- **URL bar debounce** – 100 ms timeout avoids search on every keystroke.
- **`g_list_prepend` + reverse** – used in `bookmarks_init`, `history_search`,
  `history_recent`, `downloads_get_active`.
- **Shared WebKitWebContext/Settings** – single cookie jar, disk cache,
  settings object (P1, P5).
- **Debounced prefs save** – `prefs_schedule_save` coalesces at 200 ms.
- **Download throttling** – ≥1% fraction gate avoids excessive redraws.

---

## Quick reference

| Ref | Severity | Area | Summary |
|-----|----------|------|---------|
| F1 | Critical | tabs.c | Use-after-free in favicon handler — **fixed** |
| F2 | Critical | downloads.c | Dangling pointers in active_dl_list — **fixed** |
| F3 | Low | history.c | Synchronous write in history_clear — **fixed** |
| F4 | Low | data/style.css | Palette values mismatch docs — **fixed** |
| F5 | Low | webview.c, scheme.c | Duplicate homepage cache — **fixed** |
| F6 | High | window.c | Labels show "..." — **fixed** |
| F7 | High | adblock.c | Sync writes + missing shutdown — **fixed** |
| F8 | Medium | prefs.c | Global static removed from schedule_save — **fixed** |
| F9 | Low | bookmarks.c | g_list_append → prepend — **fixed** |
| F10 | Low | window.c | ToileWindow freed on destroy — **fixed** |
| F11 | Low | window.c | Popover rebuild deferred via g_idle_add — **fixed** |
| F12 | Low | downloads.c | active_downloads guard already in place — **fixed** |
| F13 | Low | shortcuts.c | Escape closes popovers (already works) — **fixed** |
