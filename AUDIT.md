# AUDIT.md — Speed / UX Performance Audit

> Generated: 2026-05-07
> Focus: page load latency, UI responsiveness, and startup time.

---

## Summary

Toile's architecture is fundamentally sound for a minimal browser, but it
performs **synchronous file I/O on the main thread** at multiple hot-path
points. These block the GTK event loop and delay both startup and navigation.
Three systemic issues account for ~80% of the performance debt:

1.  **Synchronous disk writes on every page load** (`history_add`)
2.  **Synchronous disk reads on every new tab** (`load_home`)
3.  **Widget trees rebuilt from scratch on every popover open**

---

## Critical

### C1 — history_add() writes to disk synchronously on every navigation

**File:** `src/history.c:98-109`
**Impact:** Every page load ends with a blocking `fopen("/a")` + `fprintf` +
`fclose` on the main thread. On slow storage (spinning disk, NFS home,
VM-backed filesystem) this adds 5–50 ms of frozen UI at the end of every
navigation.

```c
FILE *f = fopen(path, "a");
if (f) {
    fprintf(f, "%" G_GINT64_FORMAT "\t%s\t%s\n", e->timestamp, e->url, e->title);
    fclose(f);
}
```

**Fix:** Buffer writes with an idle-callback flush:
- Accumulate entries in a `GQueue` during navigation
- Schedule a `g_idle_add()` (or `g_timeout_add_seconds(2)`) that drains the
  queue with a single `fopen`/batch-`fprintf`/`fclose`
- Flush synchronously on `history_shutdown()` so nothing is lost on quit

### C2 — load_home() reads homepage.html from disk on every new tab

**File:** `src/webview.c:30-44`
**Impact:** Every `Ctrl+T` or middle-click-open-tab calls
`g_file_get_contents("homepage.html")`, which is a synchronous `read()` +
`malloc` + `memcpy`. Over the course of a session with many tabs, this is
repeated I/O for the same immutable file.

```c
if (g_file_get_contents(path, &content, &length, NULL)) {
    webkit_web_view_load_html(wv, content, "toile://home");
    g_free(content);
}
```

**Fix:** Cache the homepage HTML in a `static char *` after the first read.
Free it on shutdown. Similarly, cache the result of `find_data_file()`
(the resolved data directory) so `/proc/self/exe` isn't re-read every call.

### C3 — bookmarks_persist() rewrites entire file on every add/remove

**File:** `src/bookmarks.c:26-44`
**Impact:** Every `Ctrl+D` bookmark or `×` remove triggers a full file
rewrite: `fopen("w")`, iterate the entire list, `fprintf` each entry,
`fclose`. For a user with 100+ bookmarks this is hundreds of lines of
`fprintf` + disk write per operation.

**Fix:** Same buffering strategy as C1 — defer persistence to an idle
callback. Set a dirty flag; flush coalesced changes in one batch.

---

## High

### H1 — Start-up blocks on I/O before first paint

**File:** `src/toile.c:15-16`, `src/window.c:471,473`
**Impact:** The `main()` function calling sequence is:

```
bookmarks_init()   → fopen + fgets + fclose    (disk I/O)
history_init()     → fopen + fgets + fclose    (disk I/O)
window_new()
  prefs_load()     → fopen + fgets + fclose    (disk I/O)
  load_css()       → gtk_css_provider_load     (disk I/O)
  ...
  gtk_widget_show_all()
  tabs_new_tab()   → WebKit init + load_home   (disk I/O + process fork)
```

Every one of these is synchronous on the main thread. The window frame
cannot appear until all I/O completes. On a cold cache the delay is
perceptible.

**Fix:**
- Move `bookmarks_init` and `history_init` to an idle callback after
  `gtk_widget_show_all()` — the data isn't needed before first interaction.
- `load_css()` could also be deferred; the default GTK theme is acceptable
  for one frame.
- At minimum, swap the order: call `window_new()` first (which shows the
  window immediately), then do bookmarks/history init asynchronously.

### H2 — window_bookmarks_show / window_history_show destroy and rebuild the entire popover

**File:** `src/window.c:130-203` (bookmarks), `src/window.c:231-293` (history)
**Impact:** Every invocation of `Ctrl+B` or `Ctrl+H` tears down the old
popover and rebuilds the full widget tree (GtkBox, GtkScrolledWindow,
GtkListBox, N labels + buttons). For users with hundreds of bookmarks,
this is thousands of widget allocations + `g_signal_connect` calls.

```c
if (tw->popover_bmarks)
    gtk_widget_destroy(tw->popover_bmarks);
...
for (GList *l = bmarks; l; l = l->next) {
    // create GtkBox, 2x GtkLabel, GtkButton, BmRowData, list_row...
}
```

**Fix:** Build the popover once. Connect signals once. On subsequent opens,
just call `gtk_popover_popup()` on the cached widget. If the data changes
(e.g. bookmark added/removed), update the affected row in-place or rebuild
only then.

### H3 — WebKit performance settings are minimal

**File:** `src/webview.c:48-52`
**Impact:** Only two settings are configured: JS enabled and page cache
enabled. The following are left at WebKit defaults (which favour feature
completeness over speed):

| Missing setting | Effect |
|-----------------|--------|
| `set_cache_model(WEBKIT_CACHE_MODEL_WEB_BROWSER)` | Increases disk cache size — faster back/forward |
| `set_enable_media(FALSE)` | Skips loading media engine — lighter page loads |
| `set_enable_webaudio(FALSE)` | Skips audio engine init per page |
| `set_enable_smooth_scrolling(FALSE)` | Reduces paint overhead per scroll frame |
| `set_enable_hyperlink_auditing(FALSE)` | Eliminates ping requests |

**Fix:** Apply these in `wrap_in_scroll()`. The media/webaudio flags
especially matter for a "minimal browser" targeting old hardware.

### H4 — g_list_append() in bookmarks_init() is O(n²)

**File:** `src/bookmarks.c:72`
**Impact:** Each `g_list_append()` walks the entire list to find the tail.
For a bookmark file with N entries this is O(N²). `history_init()` avoids
this by using `g_list_prepend()` + one `g_list_reverse()`.

```c
bm_list = g_list_append(bm_list, b);   // O(n) per call
```

**Fix:** Match the history.c pattern: `g_list_prepend()` + `g_list_reverse()`
after the read loop.

### H5 — history_search() uses g_list_append() per result

**File:** `src/history.c:112-124`
**Impact:** `history_search()` returns a new GList built with
`g_list_append()`, which is O(k²) in the number of results. Called on every
keystroke in the URL bar.

**Fix:** Use `g_list_prepend()` and let the caller reverse, or build the
list with `g_ptr_array` and convert. Alternatively, cap the max results
at a smaller number (currently 8 is fine, but the append cost adds up for
every keystroke).

---

## Medium

### M1 — on_urlbar_changed fires on every keystroke with no debounce

**File:** `src/window.c:315-337`
**Impact:** The `"changed"` signal fires for every character typed in the URL
bar. Each call clears the store, searches the full history list, and rebuilds
the completion store. For a 5000-entry history, this means 5000 `strstr()`
calls per keystroke.

**Fix:** Add a ~100 ms debounce timer. Cancel + restart on each keystroke;
only actually search when the user pauses typing.

### M2 — on_title_changed iterates all N tabs for every title update

**File:** `src/tabs.c:286-297`
**Impact:** Every page title change walks the entire notebook page list to
find the matching `ToileTab`. With 20+ tabs open, this is 20 iterations of
`g_object_get_data` + pointer comparison, multiplied by every `notify::title`
emission (which can fire multiple times per page load).

**Fix:** Store a back-pointer to `ToileTab` in the `WebKitWebView` user data
via `g_object_set_data()`, giving O(1) lookup.

### M3 — find_data_file() reads /proc/self/exe on every call

**File:** `src/webview.c:13-26`
**Impact:** Called at least once per new tab (via `load_home()`) and once on
startup (via `load_css()`). Each call resolves the symlink, allocates
multiple strings, and builds paths.

**Fix:** Cache `static char *data_dir` after the first successful resolution.

### M4 — Download progress signals cause frequent GTK redraws

**File:** `src/downloads.c:55-61`
**Impact:** `notify::estimated-progress` fires at high frequency during a
download (potentially 30+ times/second). Each call updates the progress bar
fraction, which triggers a GTK widget queue-redraw.

**Fix:** Throttle the handler: only update the progress bar if the fraction
has changed by ≥ 1% since the last visible update, or rate-limit to ~10 Hz
with a time check.

### M5 — prefs_save() called on theme toggle writes full config file

**File:** `src/window.c:370`
**Impact:** Every `Ctrl+Shift+D` (theme toggle) triggers a full
`prefs_save()` which does `fopen("w")` + 3× `fprintf` + `fclose`. For a
rapid theme toggle (e.g. user trying both themes), this is repeated disk
I/O.

**Fix:** Defer `prefs_save()` to a brief idle timeout, coalescing multiple
toggles into one write.

### M6 — config.mk uses -O2 but not -flto

**File:** `config.mk:10`
**Impact:** No link-time optimization. For a single-binary C99 project with
many small translation units (`toile.c` → `downloads.c`), LTO can
significantly reduce code size and improve I-cache behaviour.

**Fix:** Add `-flto` to both `CFLAGS` and `LDFLAGS` (if the compiler
supports it).

---

## Low

### L1 — webview_clean_uri() allocates a new string even when no change is needed

**File:** `src/webview.c:89-99`
**Impact:** When the input already has a scheme, `g_strdup(input)` is called.
If the user types a full `https://...` URL, this is a redundant allocation
+ copy + free.

**Fix:** Return the input pointer directly (add `const` annotation) and
only allocate when prepending `https://`. Requires updating callers to not
`g_free()` in the no-change path.

### L2 — GtkListStore rebuilt from scratch on every URL keystroke

**File:** `src/window.c:322-335`
**Impact:** `gtk_list_store_clear()` + N× `gtk_list_store_append()`
re-allocates the model on every keystroke. For small result sets (≤ 8) the
cost is negligible, but the pattern is wasteful.

**Fix:** Reuse store slots with `gtk_list_store_set()` when possible, or
accept as-is — acceptable for ≤ 8 results.

### L3 — No WebKit process model hint

**File:** `src/webview.c` (entire)
**Impact:** WebKit2GTK defaults to multi-process mode, which uses more
memory but improves crash isolation. For a minimal browser targeting old
hardware, explicit single-process mode could reduce memory pressure.

**Fix:** Call `webkit_web_context_set_process_model()` if the target
hardware is severely memory-constrained. Not recommended for general use.

### L4 — homepage.html and style.css are not minified

**File:** `data/homepage.html` (422 lines), `data/style.css` (431 lines)
**Impact:** The homepage and CSS are served with full whitespace and
comments. The homepage is loaded via `load_html()` (not from network) so
the impact is minimal, but removing unnecessary whitespace could save
a few microseconds of parsing.

**Fix:** Optionally strip comments/whitespace at install time, or hardcode
the homepage HTML as a C string in `webview.c` to eliminate the file read
entirely (see C2).

---

## Quick Wins (ordered by effort)

| # | What | Effort | Impact |
|---|------|--------|--------|
| 1 | Cache homepage HTML in memory | 10 min | Eliminates disk read per new tab |
| 2 | Cache `find_data_file()` result | 5 min | Saves symlink read + allocs per call |
| 3 | Use `g_list_prepend` in bookmarks_init | 2 min | O(n²) → O(n) on start |
| 4 | Add WebKit perf settings (cache model, no media) | 5 min | Faster page loads, less memory |
| 5 | Defer bookmarks/history init to idle callback | 15 min | Visible startup speed improvement |
| 6 | Buffer history_add() writes | 30 min | Eliminates disk I/O from navigation hot path |
| 7 | Buffer bookmarks_persist() writes | 15 min | Eliminates disk I/O from bookmark hot path |
| 8 | Cache popover widgets | 2 hr | Eliminates widget tree rebuild per open |
| 9 | Debounce URL bar search | 15 min | Reduces searches per keystroke |
| 10 | Store ToileTab pointer in WebKitWebView data | 5 min | O(1) tab lookup in title-changed |

---

## Measurement guidance

To quantify improvements before/after:

```bash
# Startup time (wall clock until window mapped)
time ./toile &
sleep 0.5 && kill %1

# Page load (WebKit load-changed FINISHED)
# Add g_print() in on_load_changed at WEBKIT_LOAD_FINISHED with
# g_get_monotonic_time() delta

# Popover rebuild cost
# Add GTK_TRACE=1 or manually instrument window_bookmarks_show

# File I/O calls per session
strace -e trace=openat,read,write ./toile 2>&1 | wc -l
```

---

## Status (2026-05-09)

Items **1–10 of Quick Wins** all landed, plus C1, C3, H2 from the body.
The remaining body items (H1, M1, M2 are done; M4, M5, M6, L1–L4 are not)
plus everything in `TODO.md` (P1–P11, mostly WebKit/Soup network config)
are the next wave.
