# Kobo Home Assistant

- Keep the reader build independent of any Home Assistant configuration checkout. Use synthetic dashboards and mock USB storage in tests. Keep personal artwork, device data, real URLs, logins, profiles, logs, SDKs, builds and backups out of Git.
- Preserve touch geometry, the selected tab and the fresh-reply requirement across sleep. Keep changes to existing equivalents in the desktop preview and native UI in sync.
- For shipped reader changes run `python3 -B build.py --bump` and `python3 -B verify.py`. Include `versions.json` with the change. Test-only and documentation edits keep the version.
- Distinguish offline verification, USB staging and confirmed activation. Record compatibility, install and rollback steps in [the reader guide](docs/reader.md). Keep a matched archive outside the checkout for each deployed version.

## Designing a Home Assistant view for Kobo

- Keep the regular Home Assistant dashboard independent. Mirror a change when a Kobo equivalent exists. Ask before adding a new view or device to the reader.
- Design for portrait, 1072 × 1448 physical pixels with a 90-pixel native header and a browser scale of 2. Test the dashboard at 536 × 679 CSS pixels. Use one navigation bar. Leave room for the overflow menu, Wi-Fi, battery, power badge and exit.
- Prefer a white background, strong contrast, short mixed-case labels and large tap targets. Pair color with a shape, label or state. Keep the selected light's controls in a fixed area. Avoid auto-scrolling and full-screen redraws for individual changes.
- Preserve server-side permissions and read-only views. Use synthetic data to test controls. Do not send commands to live devices during UI tests.
- Test one, three and more than three tabs, long names, press and drag coordinates, loss of Wi-Fi and waking on a non-default tab. Allow input only after a fresh authenticated reply.

## Documentation

Keep the reader guide to [Overview](README.md), [Installation](docs/reader.md) and [Settings](docs/settings.md). Use native captures with synthetic content. Set `KOBO_SCREENS` to a temporary directory when running `python3 -B tests/qt.py`. Review every image before publishing.
