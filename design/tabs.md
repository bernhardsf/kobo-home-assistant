# Taking custom tabs to the reader

This is a design proposal. The current Qt build still distinguishes Reader and Custom tabs, accepts ten custom links and does not import JSON.

## One settings page

1. In [Home](../host/home.h) and [actions](../host/actions.inc), offer Standard, Custom tabs and Demo. A new profile has zero pins. A migrated Reader profile opens as a three-pin draft. Preserve the saved mode and credentials until the user saves.
2. Read an optional `tabs.json` from the app’s USB folder into a temporary draft. Allow edits before committing. Parse only the [navigation fields](README.md#preload-your-own-file). Validate in both [Qt](../host/profile.h) and [Go](../client/profile.go). Keep sign-in, server address and permissions separate. Retain the previous settings on malformed input or failed writes.
3. Render icons from a local list. Use one layout calculation for the three buttons and ⋮, shared by painting, hit testing and preview. Show four rows at a time. Page changes should redraw just the menu. Match capacity limits in Qt and Go before increasing the existing limit.

## One page or several URLs

Use the pair `(path, section)` as the target. Existing Reader tabs share one document. Map the adapter’s zero-based section to the one-based file value only at the import and export boundary. Preserve the original order of sections even when a user reorders the header.

For a change within the same document, call [the section adapter](../client/reader-tabs.js) and keep the WebSocket. For another URL, use [normal navigation](../client/navigation.go). On return to the panel, restore the section after the card attaches. Keep the selected target across sleep and require a new authenticated reply before unlocking controls.

## Populating ⋮

In the authenticated dashboard, collect the views available to the current user from that dashboard’s navigation. Send only validated relative destinations, short labels and supported icon names to the native header. Do not scrape unrelated pages, request admin access or assume every dashboard exposes its views. Keep the list in memory and clear it on sign-out, reconnect or a server change. Fall back to saved tabs when no list is available.

Deduplicate against pinned paths. Put unpinned views after custom overflow. The user’s current Home Assistant permissions still apply to every selection. Handle a missing or denied destination by returning to the previous verified view. Test accounts with different access, duplicate paths, 12+ views, revoked access, a server change and a wake on the last page.
