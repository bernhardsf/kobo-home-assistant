# Kobo Home Assistant

- Use Conventional Commits, for example `fix(wake): keep the selected tab after sleep`. Keep independent changes in separate commits and preserve published history.
- Keep the reader build independent of any Home Assistant configuration checkout. Use synthetic dashboards and mock USB storage in tests. Keep personal artwork, device data, real URLs, logins, profiles, logs, SDKs, builds and backups out of Git.
- Preserve touch geometry, the selected tab and the fresh-reply requirement across sleep. Keep changes to existing equivalents in the desktop preview and native UI in sync.
- For shipped reader changes run `python3 -B build.py --bump` and `python3 -B verify.py`. Include `versions.json` with the change. Test-only and documentation edits keep the version.
- Distinguish offline verification, USB staging and confirmed activation. Record compatibility, install and rollback steps in [the reader guide](docs/reader.md). Keep a matched archive outside the checkout for each deployed version.

## Designing a Home Assistant view for Kobo

- Follow the [Kobo dashboard style guide](.github/instructions/kobo-dashboard.instructions.md) for dashboard layouts, controls, navigation, permissions and testing. Compare with the [reference screenshots](README.md#kobo-example).
- Mirror a change only where a Kobo equivalent exists. Ask before adding a new view or device. Test one, three and more than three tabs, long names and overflow alongside the Wi-Fi, power, battery and exit controls.
- Keep the [starter dashboard](examples/home-assistant/dashboards/kobo-reader.yaml) and [reader tabs](examples/home-assistant/tabs.json) in sync. Use only placeholder entities and a generic floor plan. When sharing these rules with a Home Assistant repository, copy the style guide and link it from that repository's AGENTS.md.

## Documentation

Keep the reader guide to [Overview](README.md), [Installation](docs/reader.md) and [Settings](docs/settings.md). Use native captures with synthetic content. Set `KOBO_SCREENS` to a temporary directory when running `python3 -B tests/qt.py`. Review every image before publishing.
