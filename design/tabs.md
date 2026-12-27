# Custom tabs on the Kobo

**Settings → Dashboard & tabs → Custom tabs** edits the native header. Home Assistant owns the dashboard content and permissions. Standard keeps its own navigation. Demo runs offline.

<p>
  <img src="../docs/images/settings.png" width="38%" alt="Kobo settings with separate Home Assistant and Device groups">
  <img src="../docs/images/tabs.png" width="38%" alt="Three custom pins and import and export options">
</p>

## Files and settings

- A fresh account starts with no pins. A migrated Reader profile opens as an editable three-section draft. Back leaves the saved profile intact.
- Copy a [version 1 file](README.md#preload-your-own-file) to `.adds/kobrowser/v2/tabs.json` over USB. After ejecting, tap **Import JSON**, review the draft and choose **Save dashboard**. A malformed file leaves the draft intact.
- **Export JSON** writes the draft to `tabs-export.json` in the same directory, replacing a previous export. It includes labels, icons, relative destinations, sections, the default tab and the extra-views option. Keep sensitive information out of labels and URLs.
- Tap a tab to edit it. **Position** moves it directly into the header or overflow. The first three stay visible. Tap **⋮** for four more at a time. One file can hold up to 64 pins.

## Runtime

[Qt](../host/profile.h) validates the file and builds a new navigation object from recognized fields. The [helper](../client/profile.go) checks destinations again. The [section adapter](../client/reader-tabs.js) maps each one-based section to the existing page, so reordering a pin leaves its destination unchanged. Ordinary URLs load a new document. Wake still requires a verified reply for the selected tab.

**Include Home Assistant views** adds up to 64 unpinned views after the saved tabs. The [browser](../client/setup.in.js) reads the active dashboard’s [rendered view tabs](https://github.com/home-assistant/frontend/blob/dev/src/panels/lovelace/hui-root.ts) after verification. The [helper](../client/views.go) filters by dashboard path and keeps the list in memory. A view selected from this list gets a temporary registration for its exact URL. A failed HTTP preflight returns to the last verified pin.

Discovery depends on Home Assistant’s frontend markup. Hidden, disabled and missing tabs are skipped. A single-view or custom dashboard may expose no extra tabs. Pin other destinations manually. The offline header preview shows only saved pins on the device. The desktop demo uses simulated extra views.
