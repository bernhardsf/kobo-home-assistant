"""Offscreen desktop Qt. ARM release is built separately against Qt 6."""
import os, sys, subprocess, tempfile
from pathlib import Path
here = Path(__file__).resolve().parent
sys.path.insert(0,str(here.parent))
import build
qt = Path(os.getenv("QT5_HOME","/opt/homebrew/opt/qt@5"))
with tempfile.TemporaryDirectory() as tmp:
    work=Path(tmp)
    build.labels(work)
    fake=work/'fake'
    fake.write_text('#!'+sys.executable+'\n'+(here/'fake.py').read_text())
    fake.chmod(0o700)
    flags=['-std=c++17','-I'+str(here.parent/'host'),'-I'+tmp]
    def test(name,options,*args):
        build.run('clang++',*flags,here/(name+'.cpp'),*options,'-o',work/name)
        build.run(work/name,*args,cwd=tmp,env=dict(os.environ,QT_QPA_PLATFORM='offscreen',QT_PLUGIN_PATH=str(qt/'plugins')))
    test('session',[])
    libs=['-F'+str(qt/'lib'),'-Wl,-rpath,'+str(qt/'lib')]
    for lib in ('QtCore','QtGui','QtWidgets'):
        libs+=['-I'+str(qt/'lib'/(lib+'.framework')/'Headers'),'-framework',lib]
    test('widget',libs,fake)
    test('home',libs)
    # Compile the real plugin entry against a synthetic HomePageView, uptime,
    # storage and menu request directory. Use the same fake renderer as above.
    import shutil
    host=work/'fixture'
    shutil.copytree(build.HERE/'host',host)
    for file in list(host.glob('*.h'))+[host/'plugin.cpp',build.HERE/'launch/show-home.sh']:
        src=file.read_text().replace('/mnt/onboard',str(work)+'/usb')
        src=src.replace('/tmp/kobo-ha-open',str(work)+'/requests').replace('/proc/uptime',str(work)+'/uptime')
        if file.name=='panel.h':
            src=src.replace('qint64 sleepOffset(){','qint64 sleepOffset(){return read(runtimeRoot+"test-offset").toLongLong();')
        (host/file.name).write_text(src)
    app=work/'usb/.adds/kobrowser'
    slot=app/'v2'
    for folder in [app/'bin',slot/'settings',work/'usb/.kobo']:folder.mkdir(parents=True)
    # Exercise a real panel with compressed inactivity deadlines in this
    # disposable fixture only. widget.cpp tests the production boundaries.
    clock=host/'power.h'
    clock.write_text(clock.read_text().replace("ms<30000","ms<600").replace("ms>=300000","ms>=1500"))
    (work/'uptime').write_text('34.05 1')
    (work/'usb/.kobo/version').write_text('fixture,test,6.1.286258,0393')
    (app/'VERSION').write_text('0.1.0')
    (slot/'enabled').write_text('native-1\n')
    (slot/'private.so').touch()
    shutil.copy2(fake,slot/'panel')
    shutil.copyfile(host/'show-home.sh',slot/'show-home.sh')
    with (app/'bin/content_shell').open('wb') as f:f.truncate(121829916)
    src=(host/'plugin.cpp').read_text().split('class KoboHomeAssistantPlugin')[0]
    (work/'entry.cpp').write_text(src+(here/'entry.cpp').read_text())
    build.run(qt/'bin/moc',here/'entry.cpp','-o',work/'entry.moc')
    build.run('clang++','-I'+str(host),*flags,work/'entry.cpp',*libs,'-o',work/'entry')
    build.run(work/'entry',cwd=work,env=dict(os.environ,QT_QPA_PLATFORM='offscreen',QT_PLUGIN_PATH=str(qt/'plugins')))
