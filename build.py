"""Produce a v2 release for the pinned Clara. Never access a mounted device."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tarfile
import tempfile
import catalog
from brand import render as brand

HERE = Path(__file__).resolve().parent
DEFAULT = HERE / 'build'
SDK = Path(os.getenv('KOBUILD_KIT', HERE/'kit'/'current')).expanduser().resolve()
PLUGIN = 'libvinea-runtime-v2.so'

def run(*args, **kw):
    subprocess.run(args, check=True, **kw)

def source_id():
    """Fingerprint the code and UI shipped to the reader, excluding tests."""
    sources=[HERE/name for name in ('build.py','catalog.py','render_labels.py',
            'launch/native-menu','launch/show-home.sh','brand/render.py',
            'brand/landscape.svg','brand/icons.json','brand/kobo-home-assistant.svg')]
    for directory in ('client','display','host'):
        sources.extend(p for p in (HERE/directory).rglob('*') if p.is_file()
                       and p.suffix in {'.go','.js','.mod','.conf','.h','.cpp','.inc','.json','.c'}
                       and not p.name.endswith('_test.go'))
    h=hashlib.sha256()
    for path in sorted(sources):
        h.update(path.relative_to(HERE).as_posix().encode()+b'\0')
        h.update(hashlib.sha256(path.read_bytes()).digest())
    h.update(catalog.javascript().encode())
    return h.hexdigest()

def version(bump=False,minor_release=False):
    path=HERE/'versions.json'
    releases=json.loads(path.read_text()) if path.exists() else {}
    latest=next(reversed(releases),'2.0.0')
    fingerprint=source_id()
    if releases.get(latest)==fingerprint:
        return latest
    if not bump:
        raise SystemExit('Kobo code changed. Run build.py --bump to record the next version.')
    major,minor,patch=map(int,latest.split('.'))
    new=f'{major}.{minor+1}.0' if minor_release else f'{major}.{minor}.{patch+1}'
    releases[new]=fingerprint
    path.write_text(json.dumps(releases,indent=2)+'\n')
    return new

def setup():
    parts = ['const koboRuntimeVersion='+json.dumps(version())+';', catalog.javascript(), (HERE/'client/tools.js').read_text()]
    template = (HERE/'client'/'setup.in.js').read_text()
    assert template.count('// CATALOG_AND_PANEL') == 1
    return (template.replace('// CATALOG_AND_PANEL', '\n'.join(parts))
            .replace('// STANDARD_VIEW', (HERE/'client/standard.js').read_text())
            .replace('// PRIVATE_VIEW', (HERE/'client/reader-tabs.js').read_text()))

def client(work):
    dst = work / 'client'
    shutil.copytree(HERE/'client', dst, ignore=shutil.ignore_patterns('setup.js'))
    (dst/'setup.js').write_text(setup())
    run('go','test','-race','-count=1','.',cwd=dst)
    return dst

def labels(work):
    brand.render(header=work/'launch-image.h')
    (work/'release.h').write_text('#define KOBO_RELEASE "' +version()+'"\n')
    # Generate the original six-language v1 tab, icon and meter bitmaps.
    run(sys.executable,'-B',HERE/'render_labels.py',work/'bar-labels.h')
    data = {row[0]:row for row in catalog.rows}
    with (work/'labels.h').open('w') as f:
        for key,values in [('codes',list(catalog.languages)),('opening',data['Opening Home Assistant…']),
                          ('returning',data['Reconnecting to Home Assistant…'])]:
            f.write('static const char *const '+key+'[] = {'+
                    ','.join(json.dumps(v,ensure_ascii=False) for v in values)+'};\n')

def build(work, dest):
    release = version()
    if not (SDK/'qt6/bin/cc').is_file():
        raise SystemExit("Set KOBUILD_KIT to the Kobo SDK directory containing qt6, tools-6.5.2 and host.")
    src = client(work)
    labels(work)
    target = SDK/'qt6'
    os.environ['KOBUILD_ARM_SDK'] = str(SDK/'host')
    dest.mkdir(exist_ok=True, parents=True)
    run('go','build','-buildvcs=false','-trimpath','-ldflags=-s -w','-o',dest/'panel','.',
        cwd=src,env=dict(os.environ,GOARM='7',GOARCH='arm',GOOS='linux',CGO_ENABLED='0'))
    flags = ['-Os','-Wall','-Wextra','-Werror','-Wno-unused-command-line-argument',
             '-fPIC','-shared','-Wl,-z,defs']
    run(target/'bin/cc',*flags,HERE/'display/private.c','-ldl','-o',dest/'private.so')
    inc = ['-I'+str(target/'qt/include'/dir) for dir in ('','QtCore','QtGui','QtWidgets')]
    inc.extend(['-I'+str(work),'-I'+str(HERE/'host')])
    run(SDK/'tools-6.5.2/libexec/moc',*inc,HERE/'host/plugin.cpp','-o',work/'plugin.moc')
    run(target/'bin/c++','-std=c++17','-Wno-deprecated-literal-operator',*flags,'-fvisibility=hidden','-fvisibility-inlines-hidden',
        '-Wl,-soname,'+PLUGIN,'-DQT_NO_DEBUG',*inc,HERE/'host/plugin.cpp','-L'+str(target/'qt/lib'),
        '-lQt6Widgets','-lQt6Gui','-lQt6Core','-ldl','-o',work/PLUGIN)
    run(SDK/'host/bin/llvm-strip','--strip-unneeded',work/PLUGIN,dest/'private.so')
    for path in [work/PLUGIN,dest/'private.so',dest/'panel']:
        hdr = path.read_bytes()[:20]
        assert hdr[:6]==b'\x7fELF\x01\x01' and hdr[18:]==b'\x28\x00'
    shutil.copyfile(src/'fonts.conf',dest/'fonts.conf')
    # Keep the menu outside Nickel's plugin archive.
    (dest/'launch').mkdir(exist_ok=True)
    for name in ('native-menu','show-home.sh'):
        shutil.copyfile(HERE/'launch'/name,dest/'launch'/name)
    with tarfile.open(dest/'Kobo.tgz','w:gz',format=tarfile.USTAR_FORMAT) as archive:
        entry=tarfile.TarInfo('imageformats/'+PLUGIN)
        entry.mode=0o755
        entry.size=(work/PLUGIN).stat().st_size
        with (work/PLUGIN).open('rb') as binary:
            archive.addfile(entry,binary)
    files = ['panel','fonts.conf','private.so','Kobo.tgz']
    manifest = {name:hashlib.sha256((dest/name).read_bytes()).hexdigest() for name in files}
    (dest/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n')
    if release!=version():
        raise SystemExit('Sources changed during build. Rebuild the package.')
    (dest/'VERSION').write_text(release+'\n')
    print('Built Kobo v'+release,dest)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('--out',type=Path,default=DEFAULT/'package')
    parser.add_argument('--bump',action='store_true',help='Increment the patch version only for changed runtime inputs')
    parser.add_argument('--minor',action='store_true',help='Start a new minor release with --bump')
    args=parser.parse_args()
    if args.minor and not args.bump:parser.error('--minor requires --bump')
    if args.bump:
        print('Kobo v'+version(bump=True,minor_release=args.minor))
    with tempfile.TemporaryDirectory() as job:
        build(Path(job),args.out.resolve())
