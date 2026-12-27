"""Remove Kobo Home Assistant from USB and prepare the on-reader plugin cleanup."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import tarfile
import tempfile

import native as n

MENU = n.NM + 'kobo-home'
PARKED = n.APP + '.kha-removing'
PLUGIN_DIR = '/usr/local/Kobo/imageformats/'
KEEP = {'settings', 'sleep-images', 'tabs.json', 'tabs-export.json'}
RUNTIME = {*n.FILES, 'enabled', 'queued.sha256', 'show-home.sh', 'profile.json',
           'legacy-origin', 'entry.log', '.DS_Store'}


def finish_menu(package, installed=None):
    # Qt extracts this file on the system partition, inaccessible over USB.
    name, data = n.plugin_file(package)
    target = installed or name
    n.require(target == name or (name == n.PLUGIN and n.legacy_plugin(target)), 'Unknown plugin location')
    checksum = hashlib.sha256(data).hexdigest()
    return (
        'menu_item:main:Finish uninstall:cmd_output:8000:'
        f'set -e; p={PLUGIN_DIR}{target}; m=/mnt/onboard/{MENU}; '
        f'test ! -e /mnt/onboard/{n.SLOT.rstrip("/")}; test ! -e /mnt/onboard/{PARKED}; '
        'test ! -L "$p"; test -f "$m"; '
        'if test -e "$p"; then test -f "$p"; '
        'sum=$(sha256sum "$p" || busybox sha256sum "$p"); '
        f'test "$sum" = "{checksum}  $p" || {{ echo "Plugin mismatch. Stopped."; exit 1; }}; '
        'rm "$p"; fi; test ! -e "$p"; rm "$m"; sync; '
        'echo "Home Assistant removed. Restart the reader."\n'
    ).encode()


def inventory(folder):
    """Never follow a link or discard unrelated files copied to the app root."""
    saved = {}
    for item in folder.iterdir():
        name = item.name
        n.require(not item.is_symlink(), 'Unexpected app link')
        if name in ('settings', 'sleep-images'):
            n.require(item.is_dir(), 'Expected an app directory')
            saved.update(inventory_files(item))
        else:
            n.require(item.is_file() and (name in RUNTIME or name in KEEP or
                      re.fullmatch(r'session(?:\.[1-4])?\.log|session-[\w-]{32}', name)),
                      'Move unrecognized files out of the v2 folder first.')
            if name in KEEP:
                saved[name] = n.digest(item)
    return saved


def inventory_files(folder):
    saved = {}
    for item in folder.iterdir():
        n.require(not item.is_symlink() and item.is_file(),
                  'Move links and nested folders out of app settings and pictures first.')
        saved[folder.name + '/' + item.name] = n.digest(item)
    return saved


def inspect(drive, package):
    n.preflight(drive)
    version = (package / 'VERSION').read_text().strip()
    n.require(version in json.loads((n.HERE / 'versions.json').read_text()), 'Unknown release')
    hashes = n.release(package, version)
    slot, menu, parked = drive / n.SLOT, drive / MENU, drive / PARKED
    n.require(not menu.is_symlink() and not parked.is_symlink(), 'Unexpected removal link')
    n.require(not n.other_launcher(drive), 'Another launcher is installed')
    entry = menu.read_bytes() if menu.exists() else None
    if not slot.exists():
        # After parking the app the receipt can be gone. Reconstruct and
        # compare the entire command before accepting a pending removal.
        path = (entry or b'').partition(('p=' + PLUGIN_DIR).encode())[2].partition(b';')[0]
        finish = finish_menu(package, path.decode())
        n.require(entry == finish, 'No matching installation or pending removal')
        return finish, parked if parked.exists() else None
    n.require(not parked.exists(), 'Inspect the previous interrupted uninstall first.')
    for name in ('enabled', 'show-home.sh', 'queued.sha256'):
        n.require(not (slot / name).is_symlink(), 'Unexpected launcher link')
    finish = finish_menu(package, n.current(drive, hashes))
    n.require((slot / 'show-home.sh').read_bytes() == (package / 'launch/show-home.sh').read_bytes(),
              'Unknown launcher script')
    enabled = slot / 'enabled'
    if enabled.exists():
        n.require(enabled.read_bytes() == n.NATIVE and
                  entry in (finish, (package / 'launch/native-menu').read_bytes()), 'Unknown launcher')
    else:
        n.require(entry in (None, finish), 'Unknown disabled launcher')
    return finish, slot


def uninstall(drive, package, destination=None, *, forget=False):
    """No destination means read-only. Use a private off-reader backup on apply."""
    finish, folder = inspect(drive, package)
    if folder is None:
        return None
    files = inventory(folder)
    changes = {MENU: finish}
    if folder != drive / PARKED:
        if forget:
            n.saved_preferences(drive)  # Never remove an unrecognized file.
            changes[n.PREFERENCES] = None
        else:
            changes[n.PREFERENCES] = n.snapshot(drive)
    if destination is None:
        return len(files)
    n.require(not destination.resolve().is_relative_to(drive.resolve()), 'Back up off the reader')
    destination.mkdir(mode=0o700, parents=True, exist_ok=False)
    for name, checksum in files.items():
        target = destination / name
        target.parent.mkdir(mode=0o700, exist_ok=True)
        shutil.copyfile(folder / name, target)
        n.require(n.digest(target) == checksum, 'Backup failed. Stopped before removal.')
    n.require(inspect(drive, package) == (finish, folder) and inventory(folder) == files,
              'Reader contents changed. Retry.')
    parked = drive / PARKED
    if folder != parked:
        n.publish(drive, changes, destination / 'launcher')
        folder.rename(parked)
    # If removal is interrupted the menu refuses to run until a retry finishes.
    shutil.rmtree(parked)
    os.sync()
    return len(files)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--apply', action='store_true', help='Back up and remove the app')
    parser.add_argument('--forget-settings', action='store_true',
                        help='Remove the USB preference snapshot instead of saving one')
    parser.add_argument('--release', type=Path, default=n.DEFAULT / ('v' + n.RELEASE) / 'release',
                        help='Original build/vX.Y.Z/release folder from the installed ZIP')
    args = parser.parse_args()
    os.umask(0o077)
    n.require(n.DRIVE.is_mount() and not n.DRIVE.is_symlink(), 'Kobo is not mounted')
    n.require(hasattr(n, 'snapshot'), 'Update native.py and uninstall.py together.')
    count = uninstall(n.DRIVE, args.release, forget=args.forget_settings)
    if count is not None:
        print('Removes the v2 app, profile, local sessions and logs. Sign out online first.')
        print('Keeps books, NickelMenu, KOBrowser, legacy logins and active sleep pictures.')
        if not (n.DRIVE / PARKED).exists():
            print('Removes the USB preference snapshot.' if args.forget_settings else
                  'Saves reader preferences for the next fresh install on this Kobo.')
        print(f'Private backup of {count} settings, tab and inactive picture files.')
        if not args.apply:
            print('Preview only. Run again with --apply to proceed.')
            return
        parent = Path.home() / '.kobo-home-assistant-backups'
        n.require(not parent.is_symlink() and not parent.resolve().is_relative_to(n.DRIVE.resolve()),
                  'Choose a private home directory outside the reader.')
        parent.mkdir(mode=0o700, exist_ok=True)
        backup = Path(tempfile.mkdtemp(prefix='uninstall-', dir=parent)) / 'backup'
        print('Backup location:', backup, flush=True)
        uninstall(n.DRIVE, args.release, backup, forget=args.forget_settings)
        portable = backup / 'launcher' / Path(n.PREFERENCES).name
        if portable.exists():
            print('Computer copy of reader preferences:', portable)
    print('Eject and restart. Tap NickelMenu → Finish uninstall, then restart again.')


if __name__ == '__main__':
    try:
        main()
    except (OSError, ValueError, tarfile.TarError) as error:
        raise SystemExit(str(error))
