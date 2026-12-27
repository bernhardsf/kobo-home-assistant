<p align="center"><img src="brand/kobo-home-assistant.svg" width="84" alt="Kobo Home Assistant"></p>

**Overview** · [Installation](docs/reader.md) · [Settings](docs/settings.md)

# Kobo Home Assistant

Turn a Kobo Clara Colour into a touch dashboard for Home Assistant. Dim a lamp, start a scene or check energy use. A short press puts the reader to sleep. Press again to return to the same tab. Choose **Kobo Home** to read a book.

**[Download v2.2.4](https://github.com/bernhardsf/kobo-home-assistant/releases/tag/v2.2.4)** · [Install on macOS](docs/reader.md) · [Set up tabs and sleep pictures](docs/settings.md)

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

## 🤖 Design a Kobo view with an agent

Give Copilot or another coding agent the [project instructions](AGENTS.md) and this prompt.

> Create a separate portrait view for my Kobo. Keep the regular dashboard unchanged. Use large touch targets, high contrast and a fixed control area so selecting a light never scrolls the page. Preserve existing permissions. Test with simulated devices.

## 🧪 Compatibility

Tested an upgrade from v2.2.0 on Clara Colour 0393, firmware 6.1.286258. Fresh installation and rollback tested on simulated USB storage only.

Independent community project · [MIT license](LICENSE)
