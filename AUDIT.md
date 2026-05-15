# AUDIT.md — Code audit

> Generated: 2026-05-15 — All items fixed.

---

Everything identified in this audit has been addressed. See commit log
for details (`hg log`). Key categories:

| Area | Fixes |
|------|-------|
| Memory safety | Use-after-free in favicon handler, dangling download list pointers, ToileWindow cleanup |
| Async I/O | history_clear, adblock persist, history_add (already), bookmarks (already) |
| GTK correctness | Popover labels (width_chars), popover rebuild deferred, prefs_schedule_save multi-window |
| UX | Private mode styling, context menu (crash + custom items), toolbar/tab height |
| Code quality | g_list_append→prepend, palette alignment, homepage cache dedup |

## What's good

- **Async I/O via idle queues** – Deferred disk writes, flush on shutdown.
- **Caching** – `find_data_file`, `load_home`, homepage HTML all cached.
- **Popover caching with dirty flags** – Rebuild only when data changes.
- **URL bar debounce** – 100 ms timeout avoids search on every keystroke.
- **Shared WebKitWebContext/Settings** – Single cookie jar, disk cache.
- **Debounced prefs save** – `prefs_schedule_save` coalesces at 200 ms.
- **Download throttling** – ≥1% fraction gate avoids excessive redraws.
