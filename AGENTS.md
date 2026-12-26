# Kobo Home Assistant

- Keep the reader build independent of any Home Assistant configuration checkout. Use synthetic dashboards and mock USB storage in tests. Keep personal artwork, device data, real URLs, logins, profiles, logs, SDKs, builds and backups out of Git.
- Preserve touch geometry, the selected tab and the fresh-reply requirement across sleep. Keep changes to existing equivalents in the desktop preview and native UI in sync.
- For shipped reader changes run `python3 -B build.py --bump` and `python3 -B verify.py`. Include `versions.json` with the change. Test-only and documentation edits keep the version.
- Distinguish offline verification, USB staging and confirmed activation. Record compatibility, install and rollback steps in [the reader guide](docs/reader.md). Keep a matched archive outside the checkout for each deployed version.
