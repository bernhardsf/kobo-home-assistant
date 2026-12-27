# How the reader works

## Launch and display

[Qt Home](../host/home.h) runs inside Kobo’s Nickel interface. It presents setup, settings and a local demo. Nickel handles USB, locking and power. A tap during startup cancels automatic launch. The dashboard uses a separate [KOBrowser process](../client/renderer.go) with a temporary profile and private pipes.

The [display library](../display/private.c) sends frames to memory. [Qt](../host/panel.h) replaces the browser toolbar with reader controls. On the supported screen, the first 90 of 1448 physical rows belong to the native header. Touch events use the remaining viewport at scale 2. Changing KOBrowser can change this offset. Test a brightness drag after browser upgrades.

## Sign-in and views

[Enrollment](../client/enroll.go) uses the Home Assistant authorization flow. The [profile](../client/profile.go) binds the selected server and view paths. The reader passes short-lived tokens to the dashboard. Account labels have no effect on permissions.

Standard and Custom tabs use [the regular frontend](../client/standard.js). An optional [three-tab adapter](../client/reader-tabs.js) supports previously migrated profiles and [custom pins](../design/tabs.md) that switch sections within a single page. The household dashboard, entities and configuration are external. Some internal plugin and file identifiers retain their original names for upgrade compatibility.

## Battery modes

Tap the letter next to Wi-Fi. The letter shows the active mode. The selector remembers the battery choice, even when charging temporarily activates Performance.

| Mode | While the dashboard is open |
| --- | --- |
| P · Performance | Keep the normal checks and renew Wi-Fi activity. |
| B · Balanced (default) | After 30 seconds without touch, check once a second and group screen changes over 500 ms. Keep Wi-Fi active. |
| E · Eco | Start like Balanced. After five minutes, pause display updates, block commands and stop renewing Wi-Fi activity. Tap once to reconnect. |

Eco leaves the browser open. Kobo controls radio shutdown, and network traffic can keep it connected. The separate sleep timer still applies. The frontlight defaults to 30 seconds in Performance and 15 seconds otherwise. An explicit timer overrides those defaults.

The dashboard estimates remaining time after at least 30 minutes and two percentage points of continuous discharge. A charge, sleep, long sampling gap or active mode change resets the estimate. The 24-hour graph stays on the reader.

## Sleep and wake

The [frontlight](../client/controller.go) dims on its own timer. The [sleep timer](../host/sleep.h) requests sleep from Nickel. A short power press also uses Nickel’s sleep handling. Normal suspend keeps the renderer and selected tab. A prompt or pause cancels unfinished gestures. The browser can show the previous frame until it receives a fresh reply.

The Wi-Fi symbol shows the local route. Controls require a fresh authenticated reply for the active tab and wake. If Wi-Fi disappeared and returned but the old socket still looks connected, a foreground check after two seconds of unanswered ping can ask Home Assistant to reconnect once. The app keeps the view open.

Since v2.1.6, a failed session request while Wi-Fi returns leaves the loaded page in memory. Qt suspends input and requests a fresh check. The helper probes when the connection returns and every two seconds while waiting. A late reply from the previous connection cannot unlock the dashboard. A new document still needs its own dashboard-ready event. Manual **Retry** can reload the page.

In v2.2.0 the helper counts time asleep when checking token expiry. It can refresh a token in the existing page. A new `dashboard document ready` event after wake identifies a page reload. A new `private browser connected` entry identifies a browser launch.

### Diagnose a slow return

Starting with v2.1.7, opening the dashboard starts a new log. Sleep, wake and reconnect stay in the same log. Copy `.adds/kobrowser/v2/session.log` and the four previous logs (`session.1.log` through `session.4.log`, newest first) privately over USB. Each new log starts with the version and the reader’s UTC time and holds up to 32 KiB. Earlier versions keep only the current log.

Use elapsed milliseconds within one session. The clock may exclude time spent asleep.

| Log entries | What to measure |
| --- | --- |
| `wake without route` → `network-ready` | Time spent waiting for the local network |
| `network-ready` → `verified` | Additional wait before controls can respond |
| `cached session reused` / `session refreshed` | The helper reused a valid token or fetched a new one |
| `wake auth rejected` | The frontend reported a failed authentication during reconnect |
| `session request unavailable` | The session request did not return a usable token |
| `connection unavailable, retaining dashboard` | The helper kept the page open and blocked input until verification |
| `wake-socket-retry` | The reader requested a replacement connection |
| `socket-ready` → `verified` | Time to confirm the new connection |
| `wake with route` → `verified` | Total wait when the link survived sleep |

A retry alone does not establish success. Record the measured intervals, app version and whether USB power changed. Keep raw logs off GitHub.
