# TODO.md — Page-load speed audit

> Updated: 2026-05-11
> Context: AUDIT.md fixes (1–10) are done — startup, navigation I/O, popovers,
> URL bar debounce, list O(n²), basic WebKit settings. Pages still load slowly.
> This file is a punch list of code changes to land next.

The previous audit covered local hot paths (file I/O, list ops, widget rebuilds).
What's left is almost entirely **WebKit/Soup/network configuration** — the
biggest single gain is going to come from items P1–P3 below.

---

## P1 — Set up an explicit WebKitWebContext shared by all webviews

**File:** `src/webview.c` (new function), `src/toile.c` (call before window_new)
**Why:** Today each `webkit_web_view_new()` falls back to the default global
context, lazily created with default settings. Several optimisations
(cookie persistence, DNS prefetching, favicon db, custom data paths) have to
be applied to a `WebKitWebContext` *before* any view exists; doing it
per-view in `wrap_in_scroll()` is too late and gets repeated N times for N
tabs.

**What to do:**
1. Add `webview_init(void)` in `webview.c`, called once from `main()` before
   `window_new()`.
2. Inside it:
   - Build paths under `g_get_user_data_dir()/toile` and
     `g_get_user_cache_dir()/toile`.
   - `webkit_website_data_manager_new(...)` with explicit
     `base-data-directory` and `base-cache-directory`.
   - `webkit_web_context_new_with_website_data_manager(dm)`.
   - Stash the context in a `static WebKitWebContext *ctx` plus expose
     `webview_context(void)`.
3. In `webview_new()` / `webview_new_related()`, replace
   `webkit_web_view_new()` with
   `webkit_web_view_new_with_context(ctx)` — guarantees one shared process
   pool, one shared cache, one cookie jar across every tab.
4. Move `webkit_web_context_set_cache_model(...,
   WEBKIT_CACHE_MODEL_WEB_BROWSER)` from `wrap_in_scroll()` to
   `webview_init()` — it's a context-level setting, not per-view.
5. Same for `webkit_web_context_set_favicon_database_directory(ctx, NULL)`
   (NULL = default path) so the favicon db is enabled.

**Impact:** Resources now actually share a disk cache across tabs. First load
of a site is unchanged, but every subsequent navigation re-uses the disk
cache. On `WEBKIT_CACHE_MODEL_WEB_BROWSER` the disk cache target is ~75 MB;
right now it's effectively memory-only because the context is recreated each
launch with default ephemeral data.

---

## P2 — Persistent cookie jar

**File:** `src/webview.c` (inside `webview_init`)
**Why:** No `cookies.sqlite` exists in `~/.local/share/toile/`. Every launch
starts logged-out everywhere — every site that requires auth re-runs its
full login flow on first load. That's hundreds of ms to several seconds
per site visited.

**What to do:**
```c
WebKitCookieManager *cm =
    webkit_website_data_manager_get_cookie_manager(dm);
char *cookie_path = g_build_filename(g_get_user_data_dir(), "toile",
                                     "cookies.sqlite", NULL);
webkit_cookie_manager_set_persistent_storage(cm, cookie_path,
    WEBKIT_COOKIE_PERSISTENT_STORAGE_SQLITE);
webkit_cookie_manager_set_accept_policy(cm,
    WEBKIT_COOKIE_POLICY_ACCEPT_NO_THIRD_PARTY);
g_free(cookie_path);
```

**Impact:** Sessions survive restarts. Massive perceived speed win on
sites the user revisits.

---

## P5 — Stop reapplying per-view settings; apply once on the shared context

**File:** `src/webview.c` `wrap_in_scroll()`
**Why:** Right now every `webview_new()` re-runs:
```c
webkit_settings_set_enable_javascript(settings, TRUE);
webkit_settings_set_enable_page_cache(settings, TRUE);
webkit_settings_set_enable_media(settings, FALSE);
... etc ...
webkit_web_context_set_cache_model(ctx, ...);
```
The settings calls are cheap individually but they fire on every Ctrl+T —
and the cache_model call is a context-level no-op repeat. Consolidate.

**What to do:**
1. Build a single `static WebKitSettings *shared_settings` in
   `webview_init()`, configured once.
2. In `wrap_in_scroll()`, call `webkit_web_view_set_settings(wv, shared_settings)`.
   WebKit will share the settings object across views.
3. Drop the per-view configuration block entirely.

**Impact:** Cleaner code; ~µs per new tab; ensures consistency.

---

## P10 — Trim history size from 5000 to 1000

**File:** `src/history.c` `HISTORY_MAX`
**Why:** `history_init()` reads up to 5000 lines into a `GList` on the main
thread before the window paints. At ~150 bytes per entry that's ~750 KB of
malloc + linked-list churn. 1000 is plenty for autocompletion and the popover
never shows more than 50.

**What to do:** Lower `HISTORY_MAX` from 5000 to 1000.

**Impact:** ~10–30 ms off cold start; smaller `history_search` working set.
2 lines, zero risk.

---

## M6 — Add `-flto` to CFLAGS/LDFLAGS

**File:** `config.mk`
**Why:** No link-time optimization. For a single-binary C99 project with
many small translation units (`toile.c` → `downloads.c`), LTO can
significantly reduce code size and improve I-cache behaviour.

**What to do:** Append `-flto` to both `CFLAGS` and `LDFLAGS`. Verify
with `make clean && make` and check for compiler support (implicit fallback
if not).

**Impact:** Smaller binary, slightly faster startup. 1 line, free.

---

## P3 — Enable DNS prefetching

**File:** `src/webview.c` in `wrap_in_scroll()` (settings block)
**Why:** WebKit has `enable-dns-prefetching` — it's OFF by default. With it
on, WebKit resolves links in the page in the background so a click goes
straight to TCP/TLS without waiting for DNS.

**What to do:**
```c
webkit_settings_set_enable_dns_prefetching(settings, TRUE);
```

**Note:** `webkit_settings_set_enable_offline_web_application_cache` is
deprecated/removed in newer WebKit builds — skip it.

**Impact:** Saves 30–200 ms on cold-DNS link clicks. Free.

---

## M4 — Throttle download progress signals

**File:** `src/downloads.c`
**Why:** `notify::estimated-progress` fires at high frequency during a
download (potentially 30+ times/second). Each call updates the progress bar
fraction, which triggers a GTK widget queue-redraw.

**What to do:** Only update the progress bar if the fraction has changed
by ≥ 1% since the last visible update, or rate-limit to ~10 Hz with a time
check.

**Impact:** Fewer unnecessary redraws during downloads.

---

## M5 — Defer prefs_save() on theme toggle

**File:** `src/window.c`
**Why:** Every `Ctrl+Shift+D` (theme toggle) triggers a full `prefs_save()`
which does `fopen("w")` + 3× `fprintf` + `fclose`. For a rapid theme toggle,
this is repeated disk I/O.

**What to do:** Defer `prefs_save()` to a brief idle timeout, coalescing
multiple toggles into one write. Follow the same pattern as `history.c` /
`bookmarks.c`.

**Impact:** Eliminates redundant writes; consistent with the existing
buffering pattern.

---

## P7 — Stop loading the homepage on background tabs

**File:** `src/tabs.c` `tabs_new_tab()`, and the WebKit `create` signal in
`tabs.c` (`on_create`).
**Why:** Currently `tabs_new_tab(tw, NULL)` always calls
`webview_load_uri(wv, prefs.home_url)` even when the new tab is opened in
the background (middle-click on a link). The user is reading another page;
spending CPU/network parsing the homepage in the background hurts the
foreground tab.

**What to do:**
- For the foreground `Ctrl+T` path: keep current behavior.
- For `on_create` (WebKit-initiated new tab): the URL is already provided by
  WebKit via `WebKitNavigationAction` → load only that URL, never the
  homepage.
- For background tabs: defer the actual `load_uri` until `switch-page`
  fires on the notebook.

**Caveat:** `notify::is-current` does not exist in GTK3. Detecting
background vs foreground requires plumbing through the `create` signal
handler or checking the notebook page position at tab creation time. Not
trivial — approach with care.

**Impact:** Foreground page parses/paints faster when background tabs are
opened.

---

## [Optional] — Shared secondary process model

**File:** `src/webview.c` (inside `webview_init`)
**Why:** WebKit2GTK defaults to `WEBKIT_PROCESS_MODEL_MULTIPLE_SECONDARY_PROCESSES`
— one network process *per webview*. On old hardware with limited RAM, a
shared process model reduces memory pressure and fork overhead.

**What to do:**
```c
webkit_web_context_set_process_model(ctx,
    WEBKIT_PROCESS_MODEL_SHARED_SECONDARY_PROCESS);
```

**Caveat:** A crash in one tab can take down others. For a single-window
browser targeting constrained hardware, this is an acceptable trade-off.
Test on the target SliTaz hardware before committing.

**Impact:** Lower memory usage with many tabs open.

---

## Discarded items

| Item | Reason |
|------|--------|
| P4 — HW accel ALWAYS | Hurts on old hardware (SliTaz target). `ON_DEMAND` is the right default. Making it a pref adds complexity for zero proven gain. |
| P6 — Pre-warm network process | `webkit_web_context_prefetch_dns()` availability uncertain in webkit2gtk 4.1 on SliTaz. prefs not loaded yet at call time. Max ~100 ms saved on first navigation only. |
| P8 — Compress URL bar search | Already solved by debounce (AUDIT.md M1) + max 8 results. `g_strstr_len` and lowercased index are micro-optimisations on a path that runs ~100 ms after the user stops typing. |
| P9 — Session restore | Feature, not a performance optimisation. Belongs in a separate feature plan. |
| P11 — clean_uri allocation | Negligible. Skip. |

---

## Suggested order

1. **P1 + P2 + P5** — single patch, shared context + cookies + settings.
   This is the trunk: everything else depends on having a shared context.
   80% of the total perf gain is here.
2. **M6** — 1 line in config.mk, orthogonal, do anytime.
3. **P10** — 2 lines in history.c. Do while waiting for WebKit testing.
4. **P3** — 1 line, apply to shared settings from P5.
5. **M4 + M5** — small idle-buffer patterns already proven in history.c.
6. **P7** — useful but requires careful plumbing. Do last.
7. **[Optional] Shared process model** — test on real SliTaz hardware.

## Verification

Add a `g_print("toile: load_finished in %ld ms\n", ...)` in
`on_load_changed` at `WEBKIT_LOAD_FINISHED`, using
`g_get_monotonic_time()` deltas captured at `WEBKIT_LOAD_STARTED`. Compare
median across 10 cold-cache loads of `https://www.slitaz.org` before/after
each PR.

Without benchmark numbers, the only thing you're optimising is intuition.
