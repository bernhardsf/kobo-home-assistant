<p align="center"><img src="brand/kobo-home-assistant.svg" width="84" alt="Kobo Home Assistant"></p>

**Overview** · [Installation](docs/reader.md) · [Settings](docs/settings.md)

# Kobo Home Assistant

Turn a Kobo Clara Colour into a touch dashboard for Home Assistant. Dim a lamp, start a scene or check energy use. A short press puts the reader to sleep. Press again to return to the same tab. Choose **Kobo Home** to read a book.

**[Download v2.2.9](https://github.com/bernhardsf/kobo-home-assistant/releases/tag/v2.2.9)** · [Install](docs/reader.md) · [Backup and restore](docs/reader.md#preferences) · [Tabs and sleep pictures](docs/settings.md)

<p align="center">
  <img src="docs/images/home.png" width="32%" alt="Open Home Assistant or return to Kobo Home">
  <img src="docs/images/demo.png" width="32%" alt="See which rooms have lights on">
  <img src="docs/images/light.png" width="32%" alt="Adjust individual lights in the living room">
</p>

## 🐑 Try it first

Unzip the release and open [design/index.html](design/index.html) locally. Select **Try the demo**, choose **Evening** under **Scenes**, then check **Lighting**. The demo runs offline without an account or device commands.

<p align="center">
  <img src="docs/images/scenes.png" width="32%" alt="Choose a lighting scene">
  <img src="docs/images/climate.png" width="32%" alt="Adjust the demo temperature">
  <img src="docs/images/energy.png" width="32%" alt="Review seven days of sample energy use">
</p>

*These are desktop captures of the native Kobo interface with sample data. Your live dashboard comes from Home Assistant.*

## 🏠 Connect your home

1. Join Wi-Fi. On the Kobo launcher tap **Connect Home Assistant**.
2. Enter the server address, such as `https://ha.example.org`. Leave the dashboard path for the next screen. Tap **Test connection**, then **Sign in to Home Assistant**.
3. Choose **Standard** for your existing navigation or **Custom tabs** for a compact header. Tap **Save dashboard** and **Open Home Assistant**.

<a name="kobo-example" id="kobo-example"></a>

## 💡 A custom dashboard on the Clara Colour

This fictional apartment has ten lamps and a Nest thermostat. Tap a bulb on the floor plan to adjust brightness and color without scrolling. Switch to **Scenes** to choose a preset for a room or a single lamp.

<p align="center">
  <img src="docs/images/custom-floor.png" width="48%" alt="Fictional floor plan with a Nest thermostat, ten lamps and color controls for Kitchen 1">
  <img src="docs/images/custom-scenes.png" width="48%" alt="Scenes grouped by room with separate controls for the bedroom lights and individual lamps">
</p>

*Native 1072 × 1448 preview with simulated device states. The home layout and scene controls come from a separately configured dashboard.*

## 🤖 Build a dashboard like this

[Set up a separate Kobo dashboard](docs/settings.md#kobo-dashboard) with a sample floor plan and a second page for scenes. The starter uses built-in cards. The screenshots use a custom card that keeps the map still and swaps controls below it.

Copy the [Kobo style guide](.github/instructions/kobo-dashboard.instructions.md) into your Home Assistant repository as `.github/instructions/kobo-dashboard.instructions.md`. For [Copilot](https://docs.github.com/en/copilot/how-tos/configure-custom-instructions/add-repository-instructions), adjust `applyTo` if your files live elsewhere. For agents using [AGENTS.md](AGENTS.md), link the guide from that file. Attach the two screenshots above and try this prompt.

> Follow the Kobo style guide. Inspect my existing lights and scenes, then build a separate Kobo dashboard with Floor plan and Scenes. Use the two custom dashboard screenshots I provide as visual references. Show me the entity mapping and a 536 × 679 preview of each view. Leave my regular dashboard untouched and wait for approval before deploying.

<a id="compatibility"></a>

## 🧪 Compatibility

| Component | Tested scope |
| --- | --- |
| Kobo Clara Colour **0393** | Firmware **6.1.286258**. Other models and firmware are blocked by the installer. |
| Reader software | NickelMenu for Qt 6 and KOBrowser **0.1.0** |
| Installer | Python 3.10+. Physical USB on macOS, simulated storage on Linux. |
| Recovery | v2.2.6 removal and reinstall confirmed on hardware. v2.2.8 to v2.2.9 upgrade confirmed on hardware. Rollback and preference restore tested on simulated USB storage. |

Check [installation and removal](docs/reader.md) before changing your reader. Use the [security policy](.github/SECURITY.md) for private reports. Include the model, firmware and app version in other reports. Keep logs and personal dashboards private.

Independent community project. Unaffiliated with Rakuten Kobo and the Open Home Foundation. [MIT license](LICENSE) · [Dependency notices](NOTICE)
