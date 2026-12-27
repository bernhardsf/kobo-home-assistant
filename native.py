"""Offline package checks and reversible USB installation on a Clara Colour."""
import argparse
import hashlib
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
# These native baselines use this same launcher and opt-in.
RELEASE=version()
PATCH_FROM=list(json.loads((HERE/'versions.json').read_text()))[-2]

def require(ok,message):
    if not ok:
        raise ValueError(message)

def digest(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()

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
    with tarfile.open(pkg/'Kobo.tgz','r:gz') as tf:
        members=tf.getmembers()
        require(len(members)==1 and members[0].isfile() and
                members[0].name=='imageformats/'+PLUGIN and members[0].mode==0o755,
                'Only the separate v2 Qt plugin is allowed')
        arm(tf.extractfile(members[0]).read())
    return hashes

def release(pkg,expected=RELEASE):
    h=validate(pkg)
    require((pkg/'VERSION').read_text().strip()==expected,'Expected native v'+expected)
    for name in ('show-home.sh','native-menu'):
        p=pkg/'launch'/name
        require(p.is_file() and not p.is_symlink() and digest(p)==digest(HERE/'launch'/name),'Wrong launcher assets')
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
    require((drive/SLOT/'queued.sha256').read_text().strip()==h['Kobo.tgz'],'Host receipt mismatch')

def changes(drive,package):
    h=validate(package)
    return {**{SLOT+k:(package/k).read_bytes() for k in FILES},
            SLOT+'queued.sha256':(h['Kobo.tgz']+'\n').encode(),UPDATE:(package/'Kobo.tgz').read_bytes()}

def publish(drive,files,backup):
    # Only program, menu and opt-in files. Never collect a profile or a session.
    require(not backup.resolve().is_relative_to(drive.resolve()),'Use a private Mac backup')
    require(not backup.exists(),'Use a fresh backup directory')
    backup.mkdir(mode=0o700,parents=True)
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

def install(drive,pkg,old,backup,action):
    preflight(drive)
    h=release(pkg)
    slot=drive/SLOT
    require(action in ('fresh','disable','enable','patch','undo-patch'),'Unknown action')
    nativeMenu=(pkg/'launch/native-menu').read_bytes()
    show=(pkg/'launch/show-home.sh').read_bytes()
    files={}
    if action=='enable':
        current(drive,h)
        require(not (slot/'enabled').exists() and not (drive/NM/'kobo-home').exists() and
                not (drive/NM/'vinea-tabs').exists() and (slot/'show-home.sh').read_bytes()==show,
                'Only a disabled native launcher can be re-enabled')
        publish(drive,{NM+'kobo-home':nativeMenu,SLOT+'enabled':NATIVE},backup)
        return
    if action in ('disable','patch','undo-patch'):
        # Both patch releases share the same menu and opt-in. Only replace
        # the runtime files and Qt package after verifying the installed pair.
        if action in ('patch','undo-patch'):
            prior=(old/'VERSION').read_text().strip()
            require(prior in (PATCH_FROM,'2.2.4','2.2.3','2.2.2','2.2.1','2.2.0','2.1.7','2.1.6','2.1.5','2.1.4','2.1.3'),'Unsupported previous release')
            previous=release(old,prior)
            if action=='patch':
                h=previous
        current(drive,h)
        require((slot/'enabled').read_bytes()==NATIVE and (drive/NM/'kobo-home').read_bytes()==nativeMenu
                and (slot/'show-home.sh').read_bytes()==show,'Unknown native launcher')
        if action in ('patch','undo-patch'):
            target=pkg if action=='patch' else old
            publish(drive,changes(drive,target),backup)
            return
        files={SLOT+'enabled':None,NM+'kobo-home':None}
        publish(drive,files,backup)
        return
    require(not (drive/NM/'kobo-home').exists() and not slot.exists() and
            not (drive/NM/'vinea-tabs').exists(),'Existing installation. Refusing to overwrite it.')
    files.update({SLOT+'show-home.sh':show, NM+'kobo-home':nativeMenu,SLOT+'enabled':NATIVE})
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
    parser.add_argument('action',choices=['fresh','disable','enable','check','freeze','patch','undo-patch'],default='check',nargs='?')
    parser.add_argument('--previous',type=Path,help='Archived previous release folder for patch or undo-patch')
    args=parser.parse_args()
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
            install(DRIVE,base/'release',prior,backup,args.action)
            os.sync()
            print('USB read-back passed. Eject, unplug and restart. Backup:',backup)
    except (OSError,ValueError,tarfile.TarError) as error:
        raise SystemExit(str(error))
