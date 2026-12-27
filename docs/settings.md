<p align="center"><img src="../brand/kobo-home-assistant.svg" width="58" alt="Kobo Home Assistant"></p>

[Overview](../README.md) · [Installation](reader.md) · **Settings**

# Reader settings

Tap **×** to leave the dashboard, then **Settings**. Use **Startup** to open Home Assistant on boot. **Language & time** changes dashboard language and the Home clock. The launcher stays in English.

## 🧭 Dashboard & tabs

Choose **Standard** for Home Assistant navigation, **Demo** for simulated controls, or **Custom tabs** to build a header. Tap **Add tab**, enter a name and a path on the same server, then choose an icon and position. Choose the default tab, **Preview** and **Save dashboard**.

<p align="center">
  <img src="images/tabs.png" width="32%" alt="Set up custom tabs and pick a default">
  <img src="images/edit-tab.png" width="32%" alt="Edit a tab name, path, icon and position">
  <img src="images/overflow.png" width="32%" alt="Open extra views from the three-dot menu">
</p>

Up to three tabs fit in the header. **⋮** lists four more per page. Selecting one temporarily moves the last header tab to the top of **⋮**. Long names shrink before they are shortened. **Include Home Assistant views** adds other visible views when available.

**Import up to 64 tabs** · Edit the [sample JSON](../design/tabs.example.json), copy it to `.adds/kobrowser/v2/tabs.json` over USB and eject. Tap **Import JSON**, review and save. **Export JSON** writes `tabs-export.json` beside it. Keep credentials out of both files.

## 🔋 Display and power

<p align="center">
  <img src="images/settings.png" width="32%" alt="Find device and dashboard settings">
  <img src="images/brightness.png" width="32%" alt="Change the frontlight and power mode">
  <img src="images/sleep.png" width="32%" alt="Set sleep and resume preferences">
</p>

| Mode | On battery |
| --- | --- |
| **P · Performance** | Keeps frequent updates and Wi-Fi activity. |
| **B · Balanced** | Groups updates after 30 seconds idle. Wi-Fi stays active. |
| **E · Eco** | Pauses updates and controls after five idle minutes. Tap to reconnect. |

Tap the battery or letter beside Wi-Fi for quick controls. **Use Performance while charging** restores your choice when unplugged. **Light off after** turns off the frontlight. **Sleep after** puts the reader to sleep. Enable **Resume dashboard on wake** to return to your last tab.

## 🌙 Sleep pictures

<p align="center">
  <img src="images/add-pictures.png" width="32%" alt="Copy PNG or JPEG images over USB">
  <img src="images/gallery.png" width="32%" alt="Let Kobo choose at random">
  <img src="images/gallery-selected.png" width="32%" alt="Choose one picture and save">
</p>

1. Back up your pictures. Connect USB and run [Add sleep images.command](../Add%20sleep%20images.command) on your Mac. On any computer, you can also copy files directly to `.adds/kobrowser/v2/sleep-images/`. Use PNG or JPEG, ideally **1072 × 1448**, up to 12 MP and 16 MB each.
2. Eject. Open **Sleep & power → Sleep screen**. Choose **Random**, tap a favorite for **One image**, or restore **Kobo default**. Tap **Save**. Save Random again after adding pictures.

Kobo chooses from `.kobo/screensaver/` and may repeat a picture. The gallery moves unused pictures back to the app folder. This also affects sleep while reading. If you only see “Sleeping”, enable **Show current read** and full-screen covers and leave a book in progress.

<details>
<summary>Tab file format and offline preview</summary>

Use version `1` and a file up to 64 KiB. Each tab needs a unique name up to 24 characters and a path on the connected server. The default tab index `first` starts at zero. Set `includeViews` to `true` for additional visible views. Leave `section` out unless the dashboard supports the [three-section adapter](../client/reader-tabs.js).

Icons include `home`, `floor-plan`, `scenes`, `car`, `light`, `energy`, `climate`, `grid`, `sun`, `moon`, `link` and `none`.

From the project root run `python3 design/preview.py design/tabs.example.json` and open `.local/tabs-preview.html`. The desktop preview simulates views and sign-in. Pictures selected there stay in the browser tab until reload.

</details>
