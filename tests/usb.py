"""Exercise fresh install, interruptions, upgrade and rollback on temporary USB trees."""
import json
from pathlib import Path
import shutil
import sys
import subprocess
import tarfile
import shlex
import tempfile
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import native as n
import uninstall as u
import sleep_images
import base64

def fixture(base):
    drive=base/'reader'
    app=drive/n.APP
    for p in [app/'bin',app/'lib',app/'share',drive/n.NM,drive/'.kobo/screensaver']:
        p.mkdir(parents=True)
    (drive/'.kobo/screensaver/picture.png').write_text('untouched')
    (drive/'.kobo/version').write_text('fixture,local,6.1.286258,0393')
    (app/'VERSION').write_text('0.1.0\n')
    with (app/'bin/content_shell').open('wb') as f:f.truncate(121829916)
    for name in ['bin/content_shell.sh','lib/ld-linux-armhf.so.3']:
        (app/name).touch()
    return drive

def reject(cmd):
    try:cmd()
    except (ValueError,OSError):return
    raise AssertionError('unexpected install')

def interrupt(drive,cmd,target=n.UPDATE):
    original=Path.rename
    cut=[]
    def fail(p,dest):
        if dest==drive/target:
            cut.append(True)
            raise OSError('simulated copy error')
        return original(p,dest)
    with patch.object(Path,'rename',fail):
        reject(cmd)
    assert cut

def fresh(base,new):
    drive=fixture(base)
    slot=drive/n.SLOT
    def stage(action,name):n.install(drive,new,None,base/name,action)
    interrupt(drive,lambda:stage('fresh','cut'))
    assert not slot.exists() and not (drive/n.NM/'kobo-home').exists()
    stage('fresh','ok')
    assert (slot/'enabled').read_bytes()==n.NATIVE and not (slot/'profile.json').exists()
    assert (slot/'settings').is_dir() and not (drive/n.APP/'ha-profile').exists()
    assert n.digest(drive/n.UPDATE)==n.digest(new/'Kobo.tgz')
    reject(lambda:stage('disable','pending'))
    (drive/n.UPDATE).unlink()
    stage('disable','remove')
    assert not (slot/'enabled').exists() and not (drive/n.NM/'kobo-home').exists()
    assert (drive/'.kobo/screensaver/picture.png').read_text()=='untouched'
    stage('enable','back')
    assert (slot/'enabled').read_bytes()==n.NATIVE and (drive/n.NM/'kobo-home').is_file()
    reject(lambda:stage('enable','again'))

def patch_roundtrip(base,new,prior):
    drive=fixture(base)
    slot=drive/n.SLOT
    n.install(drive,new,None,base/'setup','fresh')
    (drive/n.UPDATE).unlink()
    (slot/'sleep-images').mkdir()
    (slot/'sleep-images/preserved.jpg').write_text('fixture')
    profile=json.dumps({'schema':1,'key':'private','resume':False})
    (slot/'profile.json').write_text(profile)
    (slot/'session.log').write_text('wake sample')
    (slot/'settings/sleep-seconds').write_text('600')
    def stage(action,name):
        n.install(drive,new,prior,base/name,action)
    reject(lambda:stage('patch','wrong-version'))
    stage('undo-patch','restore')
    n.current(drive,n.release(prior,(prior/'VERSION').read_text().strip()))
    assert n.digest(drive/n.UPDATE)==n.digest(prior/'Kobo.tgz')
    (drive/n.UPDATE).unlink()
    assert n.saved_preferences(drive)=={'sleep-seconds':'600','resume':False}
    (slot/'settings/sleep-seconds').write_text('1800')
    interrupt(drive,lambda:stage('patch','cut'))
    assert n.saved_preferences(drive)['sleep-seconds']=='600'
    n.current(drive,n.release(prior,(prior/'VERSION').read_text().strip()))
    stage('patch','update')
    n.current(drive,n.release(new))
    assert n.digest(drive/n.UPDATE)==n.digest(new/'Kobo.tgz')
    assert (slot/'profile.json').read_text()==profile
    assert (slot/'session.log').read_text()=='wake sample'
    assert (slot/'settings/sleep-seconds').read_text()=='1800'
    assert n.saved_preferences(drive)['sleep-seconds']=='1800'
    assert (slot/'sleep-images/preserved.jpg').read_text()=='fixture'
    assert (drive/'.kobo/screensaver/picture.png').read_text()=='untouched'

@patch('uninstall.os.sync')
def migrate(base, new, old, _sync):
    """Rehearse a real previous package or an offline historical fixture."""
    drive = fixture(base)
    slot = drive/n.SLOT
    prior = (old/'VERSION').read_text().strip()
    previous = n.release(old, prior)
    name, _ = n.plugin_file(old)
    assert n.legacy_plugin(name) and name != n.PLUGIN
    (slot/'settings').mkdir(parents=True)
    original = {**n.changes(drive,old), n.NM+'kobo-home':(old/'launch/native-menu').read_bytes(),
                n.SLOT+'enabled':n.NATIVE, n.SLOT+'show-home.sh':(old/'launch/show-home.sh').read_bytes()}
    del original[n.UPDATE]
    for key, data in original.items():
        (drive/key).write_bytes(data)
    keep = {'profile.json':b'{"schema":1,"key":"fixture"}', 'session-'+32*'a':b'fixture',
            'settings/language':b'de', 'tabs.json':b'[]', 'sleep-images/sunset.png':b'fixture'}
    (slot/'sleep-images').mkdir()
    for key, data in keep.items():
        (slot/key).write_bytes(data)

    def stage(action, dest):
        n.install(drive,new,old,base/dest,action)
    def check_previous():
        assert all((drive/k).read_bytes()==v for k,v in original.items())
        assert n.current(drive,previous) is None
    def check_patch():
        assert n.current(drive,n.release(new)) == name
        assert (slot/'show-home.sh').read_bytes() == (new/'launch/show-home.sh').read_bytes()
        assert all((slot/k).read_bytes()==v for k,v in keep.items())
        with tarfile.open(drive/n.UPDATE) as archive:
            assert archive.getnames() == ['imageformats/'+name]
            assert archive.extractfile(archive.getmembers()[0]).read() == n.plugin_file(new)[1]
        (drive/n.UPDATE).unlink()

    interrupt(drive,lambda:stage('patch','interrupted'))
    check_previous()
    stage('patch','upgrade')
    check_patch()
    receipt = slot/'queued.sha256'
    saved = receipt.read_bytes()
    receipt.write_bytes(saved.replace(name.encode(),b'other.so'))
    reject(lambda:stage('undo-patch','invalid'))
    reject(lambda:u.uninstall(drive,new))
    receipt.write_bytes(saved)
    # A later release must still overwrite the one installed plugin, even
    # when both release archives now contain the generic filename.
    interim = base/'interim'
    shutil.copytree(new,interim)
    (interim/'VERSION').write_text(n.PATCH_FROM+'\n')
    with (interim/'panel').open('ab') as f:
        f.write(b'\0')
    manifest = json.loads((interim/'manifest.json').read_text())
    manifest['panel'] = n.digest(interim/'panel')
    (interim/'manifest.json').write_text(json.dumps(manifest))
    n.install(drive,new,interim,base/'second-undo','undo-patch')
    assert n.current(drive,n.release(interim,n.PATCH_FROM)) == name
    (drive/n.UPDATE).unlink()
    n.install(drive,new,interim,base/'second-patch','patch')
    check_patch()
    stage('disable','hide')
    stage('enable','show')
    stage('undo-patch','downgrade')
    assert (drive/n.UPDATE).read_bytes()==(old/'Kobo.tgz').read_bytes()
    (drive/n.UPDATE).unlink()
    check_previous()
    stage('patch','upgrade-again')
    check_patch()
    assert u.uninstall(drive,new,base/'remove') == 3
    assert (u.PLUGIN_DIR+name+';').encode() in (drive/u.MENU).read_bytes()
    assert u.uninstall(drive,new) is None


def synthetic_migration(base, new):
    import hashlib
    old = base/'historical'
    shutil.copytree(new,old)
    (old/'VERSION').write_text('2.2.6')
    name = 'libsample-runtime-v2.so'
    script = old/'launch/show-home.sh'
    script.write_text('#!/bin/sh\n# old menu\n')
    with patch.object(n,'OLD_PLUGIN_SHA',hashlib.sha256(name.encode()).hexdigest()), \
         patch.object(n,'OLD_SCRIPT_SHA',n.digest(script)):
        (old/'Kobo.tgz').write_bytes(n.plugin_update(new,name))
        manifest = json.loads((old/'manifest.json').read_text())
        manifest['Kobo.tgz'] = n.digest(old/'Kobo.tgz')
        (old/'manifest.json').write_text(json.dumps(manifest))
        migrate(base/'migrate',new,old)
        reject(lambda:n.plugin_update(new,'unrelated.so'))
        reject(lambda:n.plugin_update(old,n.PLUGIN))
        script.write_bytes(b'changed')
        reject(lambda:n.release(old,'2.2.6'))


@patch('uninstall.os.sync')
def removal(base, package, _sync):
    drive = fixture(base)
    slot, menu = drive/n.SLOT, drive/u.MENU
    n.install(drive, package, None, base/'setup', 'fresh')
    reject(lambda: u.uninstall(drive, package))
    (drive/n.UPDATE).unlink()
    (slot/'sleep-images').mkdir()
    (slot/'sleep-images/art.jpg').write_bytes(b'art')
    (slot/'tabs-export.json').write_text('[]')
    (slot/'settings/language').write_text('de')
    (slot/'profile.json').write_text(json.dumps({'schema':1,'origin':'private','key':'private'}))
    for name in ('session-' + 'a'*32, 'session.1.log', 'entry.log'):
        (slot/name).write_bytes(b'private')
    extra = drive/n.NM/'other'
    extra.write_bytes(b'other')
    original = menu.read_bytes()
    assert u.uninstall(drive, package) == 3 and menu.read_bytes() == original
    assert not (drive/n.PREFERENCES).exists()
    reject(lambda: u.uninstall(drive, package, drive/'backup'))
    (slot/'foreign').touch()
    reject(lambda: u.uninstall(drive, package, base/'unknown'))
    (slot/'foreign').unlink()
    (slot/'sleep-images/link').symlink_to(extra)
    reject(lambda: u.uninstall(drive, package, base/'link'))
    (slot/'sleep-images/link').unlink()
    with patch.object(shutil, 'copyfile', side_effect=OSError('disk full')):
        reject(lambda: u.uninstall(drive, package, base/'full'))
    assert menu.read_bytes() == original and (slot/'profile.json').exists()
    menu.write_bytes(b'unrelated')
    reject(lambda: u.uninstall(drive, package, base/'wrong'))
    menu.write_bytes(original)
    backup = base/'private'
    remove_tree = shutil.rmtree
    def interrupt_cleanup(path, *args, **kwargs):
        if Path(path) == drive/u.PARKED:
            raise OSError('interrupted')
        return remove_tree(path, *args, **kwargs)
    with patch.object(shutil, 'rmtree', side_effect=interrupt_cleanup):
        reject(lambda: u.uninstall(drive, package, backup))
    assert (drive/u.PARKED).exists()
    assert (backup/'sleep-images/art.jpg').read_bytes() == b'art'
    assert (backup/'settings/language').read_text() == 'de'
    assert (backup/'tabs-export.json').read_text() == '[]'
    assert not any(b'private' in p.read_bytes() for p in backup.rglob('*') if p.is_file())

    # Exercise the actual one-shot NickelMenu shell command on isolated paths.
    plugin = base/'fake-plugin.so'
    plugin.write_bytes(b'wrong plugin')
    script = menu.read_text().split(':8000:',1)[1]
    script = script.replace('/mnt/onboard', shlex.quote(str(drive))).replace(
        u.PLUGIN_DIR + n.PLUGIN, shlex.quote(str(plugin))).replace('; sync;', '; true;')
    assert '/mnt/onboard' not in script and '/usr/local/Kobo' not in script
    if not shutil.which('sha256sum'):
        script = 'sha256sum() { shasum -a 256 "$@"; }; ' + script
    def finish():
        return subprocess.run(['/bin/sh', '-c', script], capture_output=True).returncode
    assert finish() and plugin.exists() and menu.exists()
    assert u.uninstall(drive, package, base/'retry') == 3
    assert not slot.exists() and not (drive/u.PARKED).exists()
    assert u.uninstall(drive, package) is None
    reject(lambda: n.install(drive, package, None, base/'early', 'fresh'))
    assert finish() and plugin.exists() and menu.exists()
    with tarfile.open(package/'Kobo.tgz') as archive:
        plugin.write_bytes(archive.extractfile('imageformats/'+n.PLUGIN).read())
    assert finish() == 0 and not plugin.exists() and not menu.exists()
    assert extra.read_bytes() == b'other'
    assert (drive/'.kobo/screensaver/picture.png').read_text() == 'untouched'
    n.install(drive, package, None, base/'reinstall', 'fresh')
    assert not (slot/'profile.json').exists() and menu.read_bytes() == original
    assert (slot/'settings/language').read_text().strip() == 'de'
    assert finish() and menu.read_bytes() == original
    (drive/n.UPDATE).unlink()
    n.install(drive, package, None, base/'disable', 'disable')
    assert u.uninstall(drive, package, base/'disabled', forget=True) == 1
    assert not (drive/n.PREFERENCES).exists()
    assert finish() == 0 and not menu.exists()


@patch('uninstall.os.sync')
def preferences(base, package, _sync):
    drive = fixture(base)
    slot, saved = drive/n.SLOT, drive/n.PREFERENCES
    def run(action, name, **kwargs):
        n.install(drive, package, None, base/name, action, **kwargs)
    run('fresh', 'new')
    (drive/n.UPDATE).unlink()
    display = {'front-light-level':'30', 'power-mode':'B1', 'language':'en',
               'front-light-seconds':'30', 'sleep-seconds':'3600'}
    options = {'zone':'Europe/Berlin', 'refresh':'Every page', 'resume':False,
               'warning':True, 'boot':False}
    for key, value in display.items():
        (slot/'settings'/key).write_text(value+'\n')
    (slot/'settings/battery-24h.json').write_text('private')
    (slot/'profile.json').write_text(json.dumps(dict(options, schema=1, origin='private',
        key='private', account='private', tabs=['private'], allow_http=True)))
    (slot/'legacy-origin').write_text('private')
    run('save-settings', 'standalone')
    assert n.saved_preferences(drive) == display | options
    assert b'private' not in saved.read_bytes() and not (drive/n.UPDATE).exists()
    (slot/'settings/language').write_text('de')
    original = saved.read_bytes()
    assert (base/'standalone'/saved.name).read_bytes() == original
    interrupt(drive, lambda: u.uninstall(drive, package, base/'cut'), n.PREFERENCES)
    assert saved.read_bytes() == original and (slot/'profile.json').is_file()
    assert (drive/u.MENU).read_bytes() == (package/'launch/native-menu').read_bytes()
    u.uninstall(drive, package, base/'removed')
    assert n.saved_preferences(drive)['language'] == 'de'
    assert (base/'removed/launcher'/saved.name).read_bytes() == saved.read_bytes()
    (drive/u.MENU).unlink()  # Finished cleanup is exercised in removal().
    interrupt(drive, lambda: run('fresh', 'reinstall-cut'))
    assert not slot.exists() and n.saved_preferences(drive)['language'] == 'de'
    run('fresh', 'again')
    assert json.loads((slot/'profile.json').read_bytes()) == dict(options, schema=1)
    assert {p.name:p.read_text().strip() for p in (slot/'settings').iterdir()} == dict(display,language='de')
    assert not (slot/'legacy-origin').exists()
    (drive/n.UPDATE).unlink()
    (slot/'settings/language').write_text('ja')
    reject(lambda: run('fresh', 'overwrite'))
    assert (slot/'settings/language').read_text() == 'ja'

    clean = fixture(base/'clean')
    target = clean/n.PREFERENCES
    target.symlink_to(saved)
    def reset():
        n.install(clean, package, None, base/'invalid','fresh')
    reject(reset)
    target.unlink()
    for bad in ({'../file':'1'}, {'origin':'private'}, {'warning':1}, {'power-mode':'B2'},
                {'language':[]}, {'front-light-level':'101'}, {'sleep-seconds':'-1'}):
        target.write_text(json.dumps({'format':'kobo-home-settings-v1','preferences':bad}))
        reject(reset)
        assert not (clean/n.SLOT).exists()
    for bad in ('x'*4097, '{}', '{"truncated"'):
        target.write_text(bad)
        reject(reset)
    n.install(clean, package, None, base/'skip', 'fresh', clean=True)
    assert not any((clean/n.SLOT/'settings').iterdir())
    assert not (clean/n.SLOT/'profile.json').exists()


if __name__=='__main__':
    new=n.DEFAULT/'package'
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp).resolve()
        reader=fixture(base/'gallery')
        (reader/n.SLOT).mkdir(parents=True)
        picture=base/'fixture.png'
        picture.write_bytes(base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jRZkAAAAASUVORK5CYII="))
        assert sleep_images.upload(reader,[picture])==(1,0)
        assert sleep_images.upload(reader,[picture])==(0,1)
        assert (reader/n.SLOT/'sleep-images/fixture.png').read_bytes()==picture.read_bytes()
        picture.rename(base/'picture.png')
        reject(lambda:sleep_images.upload(reader,[base/'picture.png']))
        assert (reader/'.kobo/screensaver/picture.png').read_text()=='untouched'
        picture.write_text('invalid')
        reject(lambda:sleep_images.upload(reader,[picture]))
        dest=base/'saved'
        n.freeze(new,dest)
        reject(lambda:n.freeze(new,dest))
        assert sorted(p.name for p in (dest/'launch').iterdir())==['native-menu','show-home.sh']
        prior=base/'prior'
        shutil.copytree(dest,prior)
        (prior/'VERSION').write_text(n.PATCH_FROM+'\n')
        # Give the prior pair distinct bytes so a skipped update cannot pass.
        manifest=n.validate(prior)
        for name in ['panel','Kobo.tgz']:
            with (prior/name).open('ab') as f:f.write(b'\0')
            manifest[name]=n.digest(prior/name)
        (prior/'manifest.json').write_text(json.dumps(manifest))
        patch_roundtrip(base/'patch',dest,prior)
        for prior_version in ['2.2.1','2.2.2','2.2.5']:
            (prior/'VERSION').write_text(prior_version+'\n')
            patch_roundtrip(base/prior_version,dest,prior)
        synthetic_migration(base,dest)
        fresh(base/'new',dest)
        removal(base/'remove',dest)
        preferences(base/'snapshot',dest)
    print('Synthetic USB fresh, interrupted install, patch, rollback, disable, uninstall, settings restore and reinstall passed.')
