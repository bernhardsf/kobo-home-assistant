<p align="center"><img src="../brand/kobo-home-assistant.svg" width="58" alt="Kobo Home Assistant"></p>

[Overview](../README.md) · **Installation** · [Settings](settings.md)

# Install on a Clara Colour

**Before you start** · You’ll need Python 3.10+, a USB data cable and a Clara Colour **0393** on firmware **6.1.286258**. Back up the reader privately and leave at least 48 MiB free. This installs a native plugin. Stop if the model or firmware differs.

**Computer requirements** · The installer uses the Python standard library. We tested macOS with a reader and Linux with simulated storage. On both, mount the reader directly at `/Volumes/KOBOeReader` with write access. The installer rejects symlinks. The source build instructions below cover macOS.

## 📦 1. Prepare the reader

- Join Wi-Fi. If needed, install [NickelMenu for Qt 6](https://github.com/nicoverbruggen/NickelMenu/releases) by placing its `Kobo.tgz` in `.kobo/`. Eject and let it finish. Then extract [kobrowser-kobo-0.1.0.zip](https://github.com/avoloshko/KOBrowser/releases/tag/v0.1.0) to the Kobo drive root. Verify browser touch and exit.
- **Installer ZIP** · Download `Kobo-Home-Assistant-v2.2.9.zip` and `SHA256SUMS` from the [v2.2.9 release](https://github.com/bernhardsf/kobo-home-assistant/releases/tag/v2.2.9). Save both in one folder and run `shasum -a 256 -c SHA256SUMS` there. Unzip after you see **OK**. If you downloaded the source archive, [build the installer](#build-from-source) first.
- Close the dashboard with **×**. Connect USB, tap **Connect** and confirm the volume is `/Volumes/KOBOeReader`.

## 🔌 2. Install from Terminal

Open Terminal in the folder containing `native.py` and run

~~~sh
python3 -B native.py check
~~~

Resolve any mismatch before continuing. Once the check passes, choose **one** command.

| Starting point | Command |
| --- | --- |
| First install or reinstall after removal | `python3 -B native.py fresh` |
| Upgrade from v2.2.6 with both ZIPs extracted side by side | `python3 -B native.py patch --previous "../Kobo-Home-Assistant-v2.2.6/build/v2.2.6/release"` |
| Upgrade from v2.1.3–2.1.7 or v2.2.0–2.2.8 in another folder | `python3 -B native.py patch --previous "/path/to/old/release"` |

Use the exact package that installed your current version. Keep both packages for rollback.

**Upgrading an existing reader?** Use `patch`. It updates the plugin in its original location and preserves the login, tabs, settings and sleep pictures. Fresh installs use `libkobo-home-assistant.so`. Installing the new plugin by hand alongside the old one could start two launchers.

After **USB read-back passed**, eject, unplug and let the update finish. Restart. Open **NickelMenu → Home Assistant → Settings → System** and confirm **v2.2.9**.

<p align="center">
  <img src="images/welcome.png" width="32%" alt="First launch with Connect Home Assistant and Try the demo">
  <img src="images/system.png" width="32%" alt="Confirm software version in System">
  <img src="images/connect.png" width="32%" alt="Test the Home Assistant address before signing in">
</p>

## 🔑 3. Sign in and verify

If already signed in, open your dashboard and check your settings. Otherwise tap **Connect Home Assistant → Server address**. Enter your trusted HTTPS address without a path, tap **Apply → Test connection** and sign in with a dedicated, limited account. Use **Keyboard** for text entry. Complete any verification in Home Assistant.

In **Standard**, set **Dashboard URL** to your view path, for example `/lovelace/home`. Tap **Save dashboard → Open Home Assistant**. Sleep for 30 seconds, then wake. Confirm the selected view and brightness return.

<p align="center">
  <img src="images/keyboard.png" width="32%" alt="Enter just the server address">
  <img src="images/standard.png" width="32%" alt="Set a view path in Standard mode">
  <img src="images/loading-4.png" width="32%" alt="Wait for the dashboard to load">
</p>

<a id="preferences"></a>

## 💾 Keep your settings

Starting with v2.2.7, **patch**, **undo-patch** and **uninstall** automatically save preferences to `.adds/kobrowser/kobo-home-settings.json` on the Kobo. The installer prints the location of a second copy on your computer. Keep it outside the installer folder before deleting old versions.

- **Save now** · With the reader connected, run `python3 -B native.py save-settings` from its matching installer. Eject after verification. Connecting USB alone does nothing.
- **Reinstall** · `python3 -B native.py fresh` restores brightness, light and sleep timers, power mode, language, clock zone, refresh, wake, warning and startup preferences. Sign in again and import tabs separately. Signing out disables automatic startup.
- **After a reset** · Reinstall the dependencies, then copy the saved JSON into `.adds/kobrowser/` before running `fresh`. The snapshot excludes server addresses, credentials, sessions, tabs and pictures.
- **Start over** · `python3 -B native.py fresh --clean` ignores the snapshot. If the installer reports an invalid file, move it off the reader before retrying.

## 🗑️ Uninstall

1. Export custom tabs. While online, tap **Settings → Connection → Sign out**. If that fails, revoke the reader session in Home Assistant. Close the app and connect over USB.
2. From the matching installer folder, preview removal. To discard the reader’s snapshot, append `--forget-settings` to both commands. Apply only after checking the preview.

~~~sh
python3 -B uninstall.py
python3 -B uninstall.py --apply
~~~

3. Eject, unplug and restart. Tap **NickelMenu → Finish uninstall** to verify and remove the native plugin. Wait for **Home Assistant removed**, then restart. Confirm the launcher and menu entry are gone before reinstalling with `native.py fresh`.

The script saves settings, exported tab files and inactive pictures under `~/.kobo-home-assistant-backups/`. It removes the v2 profile, local sessions and logs. Books, active sleep pictures, KOBrowser, NickelMenu and separate legacy logins stay in place.

**Tested on Clara Colour 0393, firmware 6.1.286258** · v2.2.6 removal restored Kobo Home and reinstall opened the welcome screen. The v2.2.8 to v2.2.9 upgrade worked on the reader. Rollback to v2.2.8 passed on simulated USB storage. If USB removal stops, reconnect and rerun the preview. If the plugin mismatches, stop and check the original release.

## 🛟 Recovery

- **Waiting for Home Assistant** · Check Wi-Fi and the server address. Controls wait for a fresh reply. Use **Retry** if needed. Copy `session.log` from `.adds/kobrowser/v2/` privately before reopening repeatedly.
- **Undo an upgrade** · Export tabs first. For older versions, switch to Standard with path `/`. Reconnect and run `python3 -B native.py undo-patch --previous "/path/to/old/release"` from the v2.2.9 folder with the same path you used for the upgrade. Eject and restart.
- **Disable or restore** · Run `python3 -B native.py disable` or `python3 -B native.py enable` from the matching release. Disabling keeps the account on disk. Sign out while online before handing the Kobo to someone else.

**Protect your account.** KOBrowser runs without Chromium’s sandbox. Open only trusted dashboards over HTTPS. Use a dedicated non-admin account and enforce permissions in Home Assistant. Hiding a tab does not restrict access. Anyone with USB access may copy a saved session. Revoke it in Home Assistant if the reader is lost.

<a id="build-from-source"></a>

<details>
<summary>Advanced · Build from source or diagnose a slow wake</summary>

Skip this build if your installer contains `build/v2.2.9/release/`. For a source checkout on Apple silicon, install Xcode command line tools, Python 3.10+, Go 1.23+, Chrome, desktop Qt 5 and the [Kobuild SDK](https://github.com/nicoverbruggen/kobuild/releases/tag/v1.0.0-rc) with ARM Qt 6.5.2. Set `KOBUILD_KIT` to the folder containing `host/`, `qt6/` and `tools-6.5.2/`.

~~~sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r requirements-dev.txt
export CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
export QT5_HOME="/opt/homebrew/opt/qt@5"
python3 -B verify.py
python3 -B native.py freeze
~~~

Freeze once, keep the matched package and return to step 2. Rebuilding can change archive hashes.

**Testing v2.3.0 on Clara Colour** · From a verified v2.2.9 install, use `python3 -B native.py patch --previous /path/to/v2.2.9/release` after freezing. Eject, restart and confirm the version. To roll back, use `undo-patch` with the same path from the v2.3.0 checkout, eject and restart. Keep both packages.

For wake diagnostics, compare elapsed milliseconds from `wake without route` to `network-ready`, then to `verified`. A token refresh can keep the page open. A new `dashboard document ready` means a document loaded. The current log and four previous sessions stay in `.adds/kobrowser/v2/`. Keep them private.

Before downgrading to an older tab format, remove surplus pins to keep the profile below 32 KiB after exporting it. A runtime rollback leaves sleep pictures in place. Back up both picture folders before removing the app.

</details>
