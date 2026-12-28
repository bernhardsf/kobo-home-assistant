<p align="center"><img src="../brand/kobo-home-assistant.svg" width="58" alt="Kobo Home Assistant"></p>

[Overview](../README.md) · [Installation](reader.md) · **Settings**

# Reader settings

Tap **×** to leave the dashboard, then **Settings**. Before sign-in, choose **Device settings**. Use **Startup** to open Home Assistant on boot. **Language & time** changes dashboard language and the Home clock. The launcher stays in English.

💾 [Keep your preferences across reinstalls](reader.md#preferences). Export custom tabs before signing out.

## 🧭 Dashboard & tabs

Choose **Standard** for Home Assistant navigation, **Demo** for simulated controls, or **Custom tabs** to build a header. Tap **Add tab**, enter a name and a path on the same server, then choose an icon and position. Choose the default tab, **Preview** and **Save dashboard**.

<p align="center">
  <img src="images/tabs.png" width="32%" alt="Set up custom tabs and pick a default">
  <img src="images/edit-tab.png" width="32%" alt="Edit a tab name, path, icon and position">
  <img src="images/overflow.png" width="32%" alt="Open extra views from the three-dot menu">
</p>

Up to three tabs fit in the header. **⋮** lists four more per page. Selecting one temporarily moves the last header tab to the top of **⋮**. Long names shrink before they are shortened. **Include Home Assistant views** adds other visible views when available.

**Import up to 64 tabs** · Edit the [sample JSON](../design/tabs.example.json), copy it to `.adds/kobrowser/v2/tabs.json` over USB and eject. Tap **Import JSON**, review and save. **Export JSON** writes `tabs-export.json` beside it. Keep credentials out of both files.

<a name="kobo-dashboard" id="kobo-dashboard"></a>

## 🏠 A separate dashboard for Kobo

Home Assistant stores the views and controls. The Kobo stores the tab names, icons and paths. This example adds **Kobo** to the Home Assistant sidebar and leaves your default dashboard unchanged.

<details>
<summary><strong>Set up Floor plan and Scenes with built-in cards</strong></summary>

**1. Copy two files to Home Assistant.** Use your configuration directory in place of `/config` if it differs. Create missing folders.

| File | Destination |
| --- | --- |
| [Dashboard YAML](../examples/home-assistant/dashboards/kobo-reader.yaml) | `/config/dashboards/kobo-reader.yaml` |
| [Generic room diagram](../examples/home-assistant/www/kobo/rooms.svg) | `/config/www/kobo/rooms.svg` |

In the YAML, replace every occurrence of `light.living_room` and `light.kitchen` with dimmable lights, and `scene.reading` and `scene.evening` with your scenes. Files in [www](https://www.home-assistant.io/integrations/http/#hosting-files) are accessible without signing in. Keep private plans and secrets out of that folder.

**2. Register the [dashboard](https://www.home-assistant.io/dashboards/dashboards/#adding-yaml-dashboards).** Back up `/config/configuration.yaml`. Merge this entry under any existing `lovelace` and `dashboards` keys. Use a free dashboard ID if `kobo-reader` already exists and update the tab paths to match.

```yaml
lovelace:
  dashboards:
    kobo-reader:
      mode: yaml
      title: Kobo
      icon: mdi:tablet
      show_in_sidebar: true
      filename: dashboards/kobo-reader.yaml
```

**3. Check the configuration, then restart Home Assistant.** Open **Kobo** in the sidebar as the intended user. Verify the map at `/kobo-reader/home` and the second view at `/kobo-reader/scenes`. The lights and scenes are live once mapped. You can check the layout without triggering either.

**4. Connect the tabs.** Export existing tabs first. Copy [tabs.json](../examples/home-assistant/tabs.json) to `.adds/kobrowser/v2/tabs.json` on the reader over USB. Eject, then choose **Settings → Dashboard & tabs → Custom tabs → Import JSON → Preview → Save dashboard**. Alternatively, add the two paths above manually.

**To undo**, restore your previous reader tabs, remove only the new dashboard entry, check the configuration and restart. Remove the two sample files if unused.

</details>

<details>
<summary><strong>Match the custom design in the screenshots</strong></summary>

The [reference dashboard](../README.md#kobo-example) uses one [Panel view](https://www.home-assistant.io/dashboards/panel/) with a custom card. The card handles light selection, the fixed control area and three internal sections. The native header switches sections through a specialized adapter. Ordinary views use separate paths. Leave `section` out of their tab definitions.

For a custom implementation, give your agent the [style guide](../.github/instructions/kobo-dashboard.instructions.md). Keep source files in the Home Assistant project. For example, register a standalone card module stored at `/config/www/kobo/panel.js` as a [JavaScript module](https://contributors.home-assistant.io/frontend/custom-ui/resources/) at `/local/kobo/panel.js`. Reference its registered card type from the dashboard YAML. The starter needs no module.

A Panel view makes one card full width. It does not hide Home Assistant’s navigation. Limit any full-screen behavior to the Kobo view and keep the browser version easy to exit.

</details>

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
| **E · Eco** | After 5 minutes, the frontlight switches off and a black **Eco · Paused** bar replaces the tabs. Tap once to reconnect. |

Tap the battery or letter beside Wi-Fi for quick controls. **Use Performance while charging** restores your choice when unplugged. **Light off after** and **Sleep after** both count from your last interaction. Eco can turn the light off sooner. Background wakes keep the pause bar in place and preserve the sleep timer. Enable **Resume dashboard on wake** to return to your last tab.

**Battery comparison · v2.3.0** · With the reader mounted, run `python3 -B battery_report.py /Volumes/KOBOeReader/.adds/kobrowser/v2/settings` from the checkout. Compare similar days at the same brightness. Active and paused Eco are separate. Sleep estimates require at least 10 seconds hidden and 90% of that time suspended. The report skips uncertain and powered intervals.

The reader records completed intervals locally in `battery-modes.jsonl` and one rotated copy (64 KiB total). It reads the gauge at transitions without setting a wake timer. These private logs include times, mode, charge levels and suspend duration.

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
