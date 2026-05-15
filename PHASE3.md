# Toile Browser — Phase 3 (privacy, cookies, internal config UI)

Source: Opus 4.7 spec. Implementation order below.

## Scope

1. toile:// URI scheme (home, about, admin, cookies, history, bookmarks, downloads, blocklist)
2. Cookie policy management (all / same-origin / none)
3. Private/ephemeral mode (Ctrl+Shift+N)
4. Adblock — simple domain blocklist

## Commit order

1. `Add toile:// URI scheme handler — home, about pages`
2. `Add toile://admin configuration UI`
3. `Add cookie policy pref + toile://cookies`
4. `Add private mode (Ctrl+Shift+N)`
5. `Add adblock with blocklist and toile://blocklist UI`

## Status

- [x] scheme.c/h + toile://home migration + toile://about
- [x] toile://admin
- [x] cookie policy
- [x] toile://cookies
- [x] private mode
- [x] adblock + toile://blocklist
- [x] toile://downloads

## Notes

- Register scheme on wk_ctx in webview_init() before window_new() — safe
- Use webkit_uri_scheme_request_finish() with GMemoryInputStream
- Admin form submission via GET query params (no POST needed)
- Private context: webkit_web_context_new_ephemeral() + separate window
