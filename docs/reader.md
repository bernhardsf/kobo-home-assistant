# Reader setup and recovery

**Experimental.** This version has passed offline tests. A real fresh installation and physical rollback still need verification. The installer targets macOS and the Clara Colour model ending in 0393 on firmware 6.1.286258. It checks the model, firmware, browser files, menu folder, free space and pending updates.

## Before USB

1. Back up the reader privately. Install [NickelMenu](https://github.com/pgaskin/NickelMenu) and [KOBrowser 0.1.0](https://github.com/avoloshko/KOBrowser/releases) separately. Confirm both work. Join Wi-Fi in Kobo.
2. [Build and verify](development.md), then run `python3 -B native.py freeze` once. This copies the matched helper, display library, fonts, menu scripts and Qt package to `build/v2.2.0/release/`. Keep a private copy outside the checkout. A freeze refuses to overwrite an archive.
3. Close the dashboard, connect USB and tap **Connect**. Confirm `/Volumes/KOBOeReader` is mounted. For wake diagnostics, copy the [session logs](runtime.md#diagnose-a-slow-return) privately.
4. Run `python3 -B native.py check`. Stop if it reports a mismatch or pending update. Changing the guard to force a different firmware can prevent startup.

## Choose one action

| Situation | Command |
| --- | --- |
| Fresh reader without an existing v2 slot | `python3 -B native.py fresh` |
| Upgrade a matched pair from v2.1.3 through v2.1.7 | `python3 -B native.py patch --previous /path/to/v2.1.7/release` |
| Reverse that patch after activation | `python3 -B native.py undo-patch --previous /path/to/v2.1.7/release` |
| Disable this version’s Home entry and opt-in | `python3 -B native.py disable` |
| Restore a disabled entry for this version | `python3 -B native.py enable` |

Use the installed version’s directory in both commands. The previous folder must be the original matched package. A rebuild can differ. A fresh install refuses to overwrite existing reader files. Keep the automatic backup under `build/v2.2.0/usb-*/`. The installer verifies file contents before reporting success.

Eject the Kobo, unplug and let it process the queued plugin. Restart if needed. USB read-back confirms staging. Open **Settings → System** or **Battery** to confirm activation. The native Home screen offers **Try the demo**. **Kobo Home** returns to reading. Use **Home Assistant** in NickelMenu to reopen the launcher.

## Dashboard & tabs

Open **Settings → Dashboard & tabs**. Choose **Standard**, **Custom tabs** or **Demo**. See [JSON import, export and overflow](../design/tabs.md). Existing Reader settings appear as three custom pins. Saving applies the change. The installer leaves your sign-in and preferences in place.

**Before downgrading** export any new pins, then select **Standard**, set the dashboard path to `/` and save. Earlier versions cannot open multiple sections on one URL or more than ten pins. For a large profile, remove extra pins before switching to Standard so the old profile stays under 32 KiB. Previously migrated users can select Reader again on the older release.

## Account safety

Use a dedicated account restricted in Home Assistant. Select **Connect Home Assistant**, test your trusted HTTPS server and sign in. Use **Keyboard** for the form. The keyboard supports printable ASCII. Cross-site sign-in redirects are blocked. Standard mode opens one view. Custom tabs point to paths on the same server.

KOBrowser runs without Chromium’s sandbox. Use only trusted views. Local HTTP exposes session traffic. Reader credentials can be copied over USB. Keep backups private. **Sign out** needs a working connection to revoke the session. Revoke lost-reader sessions in the Home Assistant profile, including older sessions kept for rollback. Resetting display preferences or disabling the plugin leaves the account on disk.

## Battery and wake test

Tap the badge beside Wi-Fi. Choose **Eco** and set **Sleep after** to 10 minutes or longer. On battery, wait five minutes without touching the dashboard. Check that **Paused** appears. Tap once to reconnect, then check that the previous tab returns. Select **Balanced** and sleep for at least 35 minutes to test session renewal. A working connection should restore the tab without loading a new page.

## Quick test

Open a view, sleep for 30 seconds, then wake. Repeat after several minutes, including a wake after the app has been open for an hour. Leave Retry untouched while the network returns. Confirm the same tab, brightness and a fresh connection. Check **×** returns to Home and the stock reader still opens. If the dashboard stalls, collect the [wake log](runtime.md) within the next four launches. Never post a raw reader backup or session file.
