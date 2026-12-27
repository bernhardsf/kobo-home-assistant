"""Offline package checks and reversible USB installation on a Clara Colour."""
import argparse
import hashlib
import io
import json
import os
from pathlib import Path
import shutil
import tarfile
from build import version
import tempfile
from build import DEFAULT, HERE, PLUGIN

DRIVE=Path('/Volumes/KOBOeReader')
FILES=('panel','private.so','fonts.conf')
NATIVE=b'native-1\n'
APP='.adds/kobrowser/'
SLOT=APP+'v2/'
NM='.adds/nm/'
UPDATE='.kobo/Kobo.tgz'
PREFERENCES=APP+'kobo-home-settings.json'
# These native baselines use this same launcher and opt-in.
RELEASE=version()
PATCH_BASELINES=tuple(json.loads((HERE/'versions.json').read_text()))[:-1]
PATCH_FROM=PATCH_BASELINES[-1]

def require(ok,message):
    if not ok:
        raise ValueError(message)

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

# Historical names are accepted only from a verified old package or receipt.
# Pin the exact names so an archive cannot redirect an update or removal.
OLD_PLUGIN_SHA = '15460e2b2995cb00a8e0a073922cbc316aa845e2b87ec01d40434cfac89f1804'
OLD_SCRIPT_SHA = 'ceb37d3c6decf3307fdc5311e6f3c3a9de9d0f52ae2a3a98138b7efb19a7b275'
OLD_MENU_SHA = 'ac8ed9009b5ac2fbc75d1c1c765cc2a21524a8dda01c13390b64886ae7004812'


def legacy_plugin(name):
    return hashlib.sha256(name.encode()).hexdigest() == OLD_PLUGIN_SHA


def other_launcher(drive):
    return any(hashlib.sha256(p.name.lower().encode()).hexdigest() == OLD_MENU_SHA
               for p in (drive/NM).iterdir())


def plugin_file(pkg):
    with tarfile.open(pkg/'Kobo.tgz', 'r:gz') as archive:
        members = archive.getmembers()
        require(len(members) == 1 and members[0].isfile() and members[0].mode == 0o755,
                'Only the separate v2 Qt plugin is allowed')
        member = members[0]
        name = member.name.removeprefix('imageformats/')
        require(member.name == 'imageformats/' + name and (name == PLUGIN or legacy_plugin(name)),
                'Unexpected plugin path')
        return name, archive.extractfile(member).read()


def plugin_update(pkg, installed):
    # Nickel extracts over the old path. Installing a second .so would load
    # two copies at startup. Keep the released binary and change only its path.
    name, data = plugin_file(pkg)
    if name == installed:
        return (pkg/'Kobo.tgz').read_bytes()
    require(name == PLUGIN and legacy_plugin(installed), 'Incompatible plugin location')
    buf = io.BytesIO()
    with tarfile.open(fileobj=buf, mode='w:gz', format=tarfile.USTAR_FORMAT) as archive:
        entry = tarfile.TarInfo('imageformats/' + installed)
        entry.mode, entry.size = 0o755, len(data)
        archive.addfile(entry, io.BytesIO(data))
    return buf.getvalue()


def validate(pkg):
    hashes=json.loads((pkg/'manifest.json').read_text())
    require(set(hashes)==set(FILES)|{'Kobo.tgz'},'Unexpected manifest')
    for name,expected in hashes.items():
        item=pkg/name
        require(item.is_file() and not item.is_symlink() and digest(item)==expected,'Build differs. Rebuild first.')
    def arm(data):
        require(data[:6]==b'\x7fELF\x01\x01' and data[18:20]==b'\x28\x00','Expected ARM Linux')
    for name in ('private.so','panel'):
        arm((pkg/name).read_bytes())
    name, data = plugin_file(pkg)
    arm(data)
    if name != PLUGIN:
        require((pkg/'VERSION').read_text().strip() in PATCH_BASELINES, 'Legacy plugin in new release')
    return hashes

def release(pkg,expected=RELEASE):
    h=validate(pkg)
    require((pkg/'VERSION').read_text().strip()==expected,'Expected native v'+expected)
    legacy = legacy_plugin(plugin_file(pkg)[0])
    for name in ('show-home.sh','native-menu'):
        p=pkg/'launch'/name
        wanted = OLD_SCRIPT_SHA if legacy and name == 'show-home.sh' else digest(HERE/'launch'/name)
        require(p.is_file() and not p.is_symlink() and digest(p)==wanted,'Wrong launcher assets')
    return h

def freeze(pkg,dest):
    # Keep only named, validated artifacts. Never replace the rollback source.
    require(version()==RELEASE,'Use the matching source tree')
    h=release(pkg)
    require(not dest.exists(),'The release is already saved')
    dest.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        temp=Path(tmp)/'release'
        (temp/'launch').mkdir(parents=True)
        for name in [*h,'manifest.json','VERSION','launch/native-menu','launch/show-home.sh']:
            shutil.copyfile(pkg/name,temp/name)
        require(release(temp)==h,'Release copy mismatch')
        temp.rename(dest)
    return h

def preflight(drive):
    for path in ('.kobo','.adds',APP,NM, SLOT,SLOT+'settings'):
        folder=drive/path
        require(folder.resolve()==folder.absolute(),'Unexpected storage link')
    for path in ('.kobo',APP,NM):
        require((drive/path).is_dir(),'Install KOBrowser and NickelMenu before V2')
    v=(drive/'.kobo/version').read_text().strip().split(',')
    require(len(v)>=4 and v[2]=='6.1.286258' and v[-1].endswith('0393'),'Model or firmware differs')
    require((drive/APP/'VERSION').read_text().strip()=='0.1.0' and
            (drive/APP/'bin/content_shell').stat().st_size==121829916,'Unsupported KOBrowser')
    for path in ('bin/content_shell.sh','lib/ld-linux-armhf.so.3','share'):
        require((drive/APP/path).exists(),'Incomplete browser dependencies')
    require(not any((drive/'.kobo'/name).exists() for name in
                    ['Kobo.tgz','KoboRoot.tgz','upgrade','update.tar','update.tar.tmp']),'Pending Kobo update')
    require(shutil.disk_usage(drive).free>=48*1024*1024,'Insufficient space')

def current(drive,h):
    for name in FILES:
        path=drive/SLOT/name
        require(not path.is_symlink() and digest(path)==h[name],'Reader runtime mismatch')
    path = drive/SLOT/'queued.sha256'
    require(not path.is_symlink() and path.stat().st_size <= 160, 'Unexpected host receipt')
    checksum, sep, slot = path.read_text().rstrip('\n').partition('  ')
    require(checksum == h['Kobo.tgz'] and (not sep or legacy_plugin(slot)), 'Host receipt mismatch')
    return slot or None


def changes(drive,package,installed=None):
    h=validate(package)
    name = plugin_file(package)[0]
    installed = installed or name
    # The receipt identifies the original release archive. Only an in-place
    # upgrade needs the alternate target. Rollback restores the original format.
    receipt = h['Kobo.tgz'] + ('  ' + installed if installed != name else '') + '\n'
    return {**{SLOT+k:(package/k).read_bytes() for k in FILES},
            SLOT+'queued.sha256':receipt.encode(), UPDATE:plugin_update(package, installed)}

# Keep a portable, non-login snapshot outside the replaceable v2 directory.
# The USB installer can run from an unpacked release without the source tree.
LIGHT_DELAYS = {'15', '30', '60', '120', '300', '600'}
SETTING_VALUES = {
    'language': {'en', 'de', 'es', 'fr', 'it', 'ja'},
    'power-mode': {mode + boost for mode in 'PBE' for boost in '01'},
    'front-light-level': {str(i) for i in range(1, 101)},
    'front-light-seconds': LIGHT_DELAYS | {'auto'},
    'sleep-seconds': LIGHT_DELAYS | {'0', '1800', '3600', '10800', '21600', '43200', '86400'},
}
PROFILE_VALUES = {
    'zone': {'Local time', 'America/Los_Angeles', 'Europe/Berlin', 'Asia/Tokyo'},
    'refresh': {'Changes', 'Every page'},
    'resume': {True, False},
    'warning': {True, False},
    'boot': {True, False},
}


def read_preference(path, limit):
    require(not path.is_symlink(), 'Unexpected settings link')
    if not path.exists():
        return None
    require(path.is_file() and path.stat().st_size <= limit, 'Invalid settings file size')
    return path.read_bytes()


def validate_preferences(values):
    allowed = SETTING_VALUES | PROFILE_VALUES
    require(isinstance(values, dict), 'Expected a settings object')
    for key, value in values.items():
        require(key in allowed and type(value) in (str, bool) and value in allowed[key],
                'Invalid or unsupported reader preference')
    return values


def saved_preferences(drive):
    raw = read_preference(drive / PREFERENCES, 4096)
    if raw is None:
        return None
    try:
        doc = json.loads(raw)
        require(isinstance(doc, dict) and set(doc) == {'format', 'preferences'}
                and doc['format'] == 'kobo-home-settings-v1', 'Unknown preference format')
        return validate_preferences(doc['preferences'])
    except (ValueError, RecursionError) as exc:
        raise ValueError('Invalid kobo-home-settings.json. Move it aside and retry.') from exc


def snapshot(drive):
    # Refuse to replace an unknown or newer format. Never copy the raw profile.
    saved_preferences(drive)
    slot = drive / SLOT
    values = {}
    for key in SETTING_VALUES:
        raw = read_preference(slot / 'settings' / key, 64)
        if raw is not None:
            values[key] = raw.decode('ascii').strip()
    raw = read_preference(slot / 'profile.json', 65536)
    if raw is not None:
        try:
            profile = json.loads(raw)
        except (ValueError, RecursionError) as exc:
            raise ValueError('Cannot read profile. Check it before saving preferences.') from exc
        require(isinstance(profile, dict) and profile.get('schema') == 1, 'Unknown profile format')
        values.update({k: profile[k] for k in PROFILE_VALUES if k in profile})
    doc = {'format': 'kobo-home-settings-v1', 'preferences': validate_preferences(values)}
    return (json.dumps(doc, sort_keys=True, indent=2) + '\n').encode()


def restore_files(drive):
    values = saved_preferences(drive) or {}
    files = {SLOT + 'settings/' + k: (v + '\n').encode()
             for k, v in values.items() if k in SETTING_VALUES}
    profile = {k: v for k, v in values.items() if k in PROFILE_VALUES}
    if profile:
        files[SLOT + 'profile.json'] = (json.dumps(dict(schema=1, **profile)) + '\n').encode()
    return files


def publish(drive,files,backup):
    # Never collect an existing profile or session in the installer backup.
    require(not backup.resolve().is_relative_to(drive.resolve()),'Use a private Mac backup')
    require(not backup.exists(),'Use a fresh backup directory')
    backup.mkdir(mode=0o700,parents=True)
    if files.get(PREFERENCES) is not None:
        # The on-reader copy will disappear during a factory reset.
        portable = backup / Path(PREFERENCES).name
        portable.write_bytes(files[PREFERENCES])
        require(portable.read_bytes() == files[PREFERENCES], 'Preference backup failed')
    before={}
    for k in files:
        p=drive/k
        require(not p.is_symlink() and (p.is_file() or not p.exists()),'Unexpected destination '+k)
        if not p.exists():
            before[k]=None
        else:
            b=backup/k
            b.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(p,b)
            before[k]=digest(p)
            require(digest(b)==before[k],'Mac backup failed')
    (backup/'inventory.json').write_text(json.dumps(before,indent=2)+'\n')
    moved=[]
    with tempfile.TemporaryDirectory(dir=drive/APP,prefix='.install-') as tmp:
        work=Path(tmp)
        for i,(k,data) in enumerate(files.items()):
            if data is not None:
                stage=work/str(i)
                stage.write_bytes(data)
                require(stage.read_bytes()==data,'Staging mismatch')
        preflight(drive)
        try:
            for i,(k,data) in enumerate(files.items()):
                p=drive/k
                if before[k] is None: require(not p.exists(),'Unexpected new file '+k)
                else:
                    require(digest(p)==before[k],'File changed during install')
                    p.rename(work/('old'+str(i)))
                moved.append((i,p))
                if data is not None:
                    (work/str(i)).rename(p)
                    require(p.read_bytes()==data,'Read-back failed')
        except BaseException:
            for i,p in reversed(moved):
                old=work/('old'+str(i))
                if old.exists():old.replace(p)
                else:p.unlink(missing_ok=True)
            raise

def install(drive,pkg,old,backup,action,*,clean=False):
    preflight(drive)
    h=release(pkg)
    slot=drive/SLOT
    require(not clean or action=='fresh','--clean is only valid for fresh')
    if action=='save-settings':
        current(drive,h)
        publish(drive,{PREFERENCES:snapshot(drive)},backup)
        return
    require(action in ('fresh','disable','enable','patch','undo-patch'),'Unknown action')
    nativeMenu=(pkg/'launch/native-menu').read_bytes()
    show=(pkg/'launch/show-home.sh').read_bytes()
    files={}
    if action=='enable':
        current(drive,h)
        require(not (slot/'enabled').exists() and not (drive/NM/'kobo-home').exists() and
                not other_launcher(drive) and (slot/'show-home.sh').read_bytes()==show,
                'Only a disabled native launcher can be re-enabled')
        publish(drive,{NM+'kobo-home':nativeMenu,SLOT+'enabled':NATIVE},backup)
        return
    if action in ('disable','patch','undo-patch'):
        source = pkg
        if action in ('patch','undo-patch'):
            prior=(old/'VERSION').read_text().strip()
            require(prior in PATCH_BASELINES,'Unsupported previous release')
            previous=release(old,prior)
            if action=='patch':
                source, h = old, previous
        installed = current(drive,h) or plugin_file(source)[0]
        require((slot/'enabled').read_bytes()==NATIVE and (drive/NM/'kobo-home').read_bytes()==nativeMenu
                and (slot/'show-home.sh').read_bytes()==(source/'launch/show-home.sh').read_bytes(),
                'Unknown native launcher')
        if action in ('patch','undo-patch'):
            target=pkg if action=='patch' else old
            publish(drive,{PREFERENCES:snapshot(drive),
                           SLOT+'show-home.sh':(target/'launch/show-home.sh').read_bytes(),
                           **changes(drive,target,installed)},backup)
            return
        files={SLOT+'enabled':None,NM+'kobo-home':None}
        publish(drive,files,backup)
        return
    require(not (drive/NM/'kobo-home').exists() and not slot.exists() and
            not other_launcher(drive),'Existing installation. Refusing to overwrite it.')
    files.update({SLOT+'show-home.sh':show, NM+'kobo-home':nativeMenu,SLOT+'enabled':NATIVE})
    if not clean:
        files.update(restore_files(drive))
    files.update(changes(drive,pkg))
    (slot/'settings').mkdir(parents=True)
    try:
        publish(drive,files,backup)
    except BaseException:
        (slot/'settings').rmdir()
        slot.rmdir()
        raise

if __name__=='__main__':
    import datetime
    os.umask(0o077)
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('action',choices=['fresh','save-settings','disable','enable','check','freeze','patch','undo-patch'],default='check',nargs='?')
    parser.add_argument('--previous',type=Path,help='Archived previous release folder for patch or undo-patch')
    parser.add_argument('--clean',action='store_true',help='Start fresh without importing saved preferences')
    args=parser.parse_args()
    if args.clean and args.action!='fresh':
        parser.error('--clean requires fresh')
    base=DEFAULT/('v'+RELEASE)
    try:
        if args.action=='freeze':
            freeze(DEFAULT/'package',base/'release')
            print('Saved the native package on the Mac. No USB change.')
            raise SystemExit(0)
        require(DRIVE.is_mount() and not DRIVE.is_symlink(),'Kobo is not mounted')
        release(base/'release')
        preflight(DRIVE)
        if args.action=='check':
            print('Compatible storage and release. No changes.')
        else:
            backup=base/('usb-'+datetime.datetime.now().strftime('%Y%m%d-%H%M%S'))
            prior=args.previous or DEFAULT/('v'+PATCH_FROM)/'release'
            install(DRIVE,base/'release',prior,backup,args.action,clean=args.clean)
            os.sync()
            if args.action in ('save-settings','patch','undo-patch'):
                print('Saved reader preferences to',DRIVE/PREFERENCES)
                print('Computer copy:',backup/Path(PREFERENCES).name)
            if args.action=='fresh' and not args.clean and (DRIVE/PREFERENCES).exists():
                print('Imported reader preferences. Sign in separately.')
            if args.action=='save-settings':
                print('USB read-back passed. Eject the reader.')
                raise SystemExit(0)
            print('USB read-back passed. Eject, unplug and restart. Backup:',backup)
    except (OSError,ValueError,tarfile.TarError) as error:
        raise SystemExit(str(error))
