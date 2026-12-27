<p align="center"><img src="brand/kobo-home-assistant.svg" width="96" alt=""></p>

# Kobo Home Assistant

Use a Kobo Clara Colour as a touch controller for your existing Home Assistant dashboards. Open a view, adjust the frontlight, put the reader to sleep and return to the selected tab. You can still go back to Kobo Home to read a book.

<p align="center">
  <img src="docs/images/home.png" width="31%" alt="Native Home Assistant launcher">
  <img src="docs/images/demo.png" width="31%" alt="Rooms in the simulated apartment">
  <img src="docs/images/energy.png" width="31%" alt="Weekly energy chart in the demo">
</p>

*Native Qt screens rendered on a desktop with simulated data.*

## 🐑 Try it offline

Open [design/index.html](design/index.html) from your local checkout in a desktop browser and select **Try the demo**. Explore four rooms, change lighting scenes or try the energy chart. The [preview](design/README.md) simulates sign-in and device actions. No reader, password or server required.

## 🏠 Bring your dashboard

| Mode | What you see |
| --- | --- |
| Standard | Your Home Assistant view with its own navigation |
| Custom tabs | [Import or edit up to 64 tabs](design/tabs.md). Three stay in the header. **⋮** shows the rest and optional dashboard views |
| Demo | A sample apartment with lights, scenes, climate and energy data |

Home Assistant controls each view’s layout and permissions. Choose a compact view there if you want to hide its sidebar. The header shows Wi-Fi status. Tap **Battery** for brightness, light timeout, sleep timer, 24-hour charge history and app version. Press **×** to leave the dashboard.

## 🔋 Power modes

Tap **P**, **B** or **E** beside Wi-Fi to choose [Performance, Balanced or Eco](docs/runtime.md#battery-modes). Balanced keeps the dashboard live. Eco pauses updates after five idle minutes. Tap once to reconnect.

## 🛠️ Developer preview · v2.2.2

This build targets **Clara Colour 0393**, firmware **6.1.286258**, [KOBrowser 0.1.0](https://github.com/avoloshko/KOBrowser) and [NickelMenu](https://github.com/pgaskin/NickelMenu). Other firmware and devices are unverified. The reader software includes a native plugin. Back up your reader before testing.

- [Build and test](docs/development.md) on macOS, including the offline browser and USB simulations.
- [Install and recover](docs/reader.md) on the supported reader. Physical testing of this standalone build is pending.
- [How it works](docs/runtime.md) covers login, sleep, Wi-Fi, rendering and troubleshooting.

Use a dedicated, limited Home Assistant account and a trusted HTTPS server. Anyone with USB storage access may be able to copy a session. See [account safety](docs/reader.md#account-safety) before signing in.

Independent community project. The [MIT license](LICENSE) covers this repository. Kobo firmware, browser, SDK and Home Assistant are separate projects.
