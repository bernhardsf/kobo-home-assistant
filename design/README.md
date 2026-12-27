# Interactive preview

Open [index.html](index.html) locally in a desktop browser. The preview uses Clara Colour proportions. **100%** shows native dimensions. **Reset** and reload clear the session.

- **Try the demo** opens a simulated apartment. Switch scenes and inspect Lighting.
- **Connect Home Assistant** simulates setup. Keep the sample address and use the simulated account approval.
- **Custom tabs** lets you edit names, paths, order and the default view. Add a fourth link to try **⋮**.
- Switch **Server up** and **Wi-Fi** off separately to compare the two failure states.

The preview makes no sign-in requests and controls no devices. Its example views are placeholders. The [native launcher](../host/home.h) is the implementation that runs on the Kobo.

## Dashboard & tabs

In **Settings → Dashboard & tabs**, select **Custom tabs**. A new setup starts empty. Choose **Add tab** or **Import JSON** and open [tabs.example.json](tabs.example.json). Tap a tab to edit its name, icon, path and position. Preview the header before saving. Import replaces the draft. Back discards the draft. **Export JSON** downloads the current draft, including the default selection.

The first three custom tabs stay visible. **⋮** shows the remaining tabs, four per page. Turn on **Include Home Assistant views** to also list simulated views from the signed-in account. A view already pinned by path is omitted. Choose a view to preview it without adding it to your saved tabs.

### Preload your own file

From the repository root run `python3 design/preview.py /path/to/tabs.json` and open `.local/tabs-preview.html`. Refresh restores the embedded preset. Regenerate after changing the source JSON or prototype. Keep both files private. Use paths and labels only, never a reader profile, passwords or tokens.

| JSON field | Meaning |
| --- | --- |
| `version` | File format version, currently `1` |
| `first` | Zero-based default tab index, initially `0` |
| `includeViews` | Include additional views in ⋮, initially `false` |
| `tabs` | Ordered list of 1–64 tabs. File limit is 64 KiB |
| `name` | Unique label up to 24 characters |
| `path` | Dashboard path or same-server URL. Export uses relative paths |
| `icon` | `home`, `floor-plan`, `scenes`, `car`, `light`, `energy`, `climate`, `grid`, `sun`, `moon`, `link` or `none` |
| `section` | Optional one-based section 1–3 for the compatible single-page panel. Omit for ordinary URLs |

The browser prototype is offline. The [native implementation notes](tabs.md) cover USB file names and how live view discovery works.
