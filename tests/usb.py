"""Exercise fresh install, interruptions, upgrade and rollback on temporary USB trees."""
import json
from pathlib import Path
import shutil
import sys
import tempfile
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import native as n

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

def interrupt(drive,cmd):
    original=Path.rename
    cut=[]
    def fail(p,dest):
        if dest==drive/n.UPDATE:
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
    (slot/'profile.json').write_text('fixture')
    (slot/'session.log').write_text('wake sample')
    (slot/'settings/sleep-seconds').write_text('600')
    def stage(action,name):
        n.install(drive,new,prior,base/name,action)
    reject(lambda:stage('patch','wrong-version'))
    stage('undo-patch','restore')
    n.current(drive,n.release(prior,(prior/'VERSION').read_text().strip()))
    assert n.digest(drive/n.UPDATE)==n.digest(prior/'Kobo.tgz')
    (drive/n.UPDATE).unlink()
    interrupt(drive,lambda:stage('patch','cut'))
    n.current(drive,n.release(prior,(prior/'VERSION').read_text().strip()))
    stage('patch','update')
    n.current(drive,n.release(new))
    assert n.digest(drive/n.UPDATE)==n.digest(new/'Kobo.tgz')
    assert (slot/'profile.json').read_text()=='fixture'
    assert (slot/'session.log').read_text()=='wake sample'
    assert (slot/'settings/sleep-seconds').read_text()=='600'

if __name__=='__main__':
    new=n.DEFAULT/'package'
    with tempfile.TemporaryDirectory() as tmp:
        base=Path(tmp).resolve()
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
        fresh(base/'new',dest)
    print('Synthetic USB fresh, interrupted install, patch, rollback and disable passed.')
