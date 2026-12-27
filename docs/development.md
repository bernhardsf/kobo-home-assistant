# Build and test

## Preview only

Open [the HTML demo](../design/index.html) directly. To run its layout checks, use Python 3.10+ and Chrome. Run commands from the repository root.

~~~sh
python3 -m venv .venv
source .venv/bin/activate
python3 -m pip install -r requirements-dev.txt
export CHROME="/Applications/Google Chrome.app/Contents/MacOS/Google Chrome"
python3 -B design/test_preview.py
~~~

## Full reader build

The tested host is Apple Silicon macOS. Install the Xcode command line tools, Go 1.23 or later, desktop Qt 5 and the [Kobuild SDK](https://github.com/nicoverbruggen/kobuild/releases/tag/v1.0.0-rc) with ARM Qt 6.5.2. The tested SDK reports commit `5e8904a3e7db260b8ba96949491fea70702308a0`. Set `KOBUILD_KIT` to the folder containing `host/`, `qt6/` and `tools-6.5.2/`. The default is `kit/current`.

~~~sh
export KOBUILD_KIT="/path/to/kit/current"
export QT5_HOME="/opt/homebrew/opt/qt@5"
python3 -B verify.py
~~~

Verification builds `build/package/`, runs Go tests with the race detector, emulates the ARM display library, exercises Qt offscreen, tests both browser paths, checks mock USB updates and runs the preview. Tests use synthetic data and temporary storage. They do not need a Home Assistant checkout, reader, login or network connection. The builder generates `client/setup.js` in a temporary Go workspace.

To capture sample screens, create an empty directory and set `KOBO_SCREENS` to its absolute path before running `python3 -B tests/qt.py`. For browser captures set `KOBO_DESIGN_PREVIEW` before running the layout checks.

## Versioning

After changing shipped inputs run `python3 -B build.py --bump`, then `python3 -B verify.py`. For a planned minor release use `python3 -B build.py --bump --minor` instead of the patch bump. Commit `versions.json` with the change. Documentation and test edits keep the existing version. Keep archived packages for any deployed source versions. The v2.2.0 installer accepts the matched archives from v2.1.3 through v2.1.7 for upgrade and rollback.

The standalone source starts at v2.1.4. The v2.1.3 record identifies the preceding reader build. Its source history, runtime archive and household configuration stay outside this repository.

## Release checks

- Build from a clean checkout. Keep the SDK, credentials, logs, browser profiles, USB backups and compiled packages out of Git.
- On the supported reader check first launch, sign-in, sign-out, a fourth tab, brightness, sleep, wake, USB transfer and recovery. Record firmware and observed behavior separately from simulation results.
- Before distributing a build, review third-party licensing and branding. Verify a fresh installation independently of upgrades.
