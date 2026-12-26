"""Offline fake client, run with a private working directory by Qt."""
import sys
import time
from pathlib import Path

def output(line):
    print(line,flush=True)
def log(text):
    with (Path(__file__).parent/'events').open('a') as stream:
        print(text,file=stream)

log('started')
progress=Path(__file__).parent/'startup-step'
if progress.exists():
    output('attached')
    output('battery 56 false')
    for cmd in sys.stdin:
        log(cmd.strip())
        if cmd.strip()=='quit':sys.exit(0)
        if cmd.strip()=='route-ready':
            for step,event in enumerate(['loading','signed-in','dashboard'],3):
                while progress.exists() and int(progress.read_text() or '0')<step:
                    time.sleep(.01)
                output(event)
# Hold at successive stages so Qt can test exactly which taps are live.
marker=Path(__file__).parent/'hold-startup'
if marker.exists():
    output('unavailable')
    for command in sys.stdin:
        log(command.strip())
        if command.startswith('activity'):
            break
    marker.unlink()
    output('exit ram-private')
    sys.exit(0)
output('attached')
output('dashboard')
output('battery 56 false')
for command in sys.stdin:
    cmd=command.strip()
    log(cmd)
    if cmd.startswith('resume '):
        _,epoch,tab=cmd.split()
        with open('panel.fb','r+b') as f:
            assert Path("panel.fb").stat().st_size==1072*1448*2
            f.write(b'\0\0'*1072*90)  # KOBrowser controls must never be displayed
            f.write(b'\x00\xf8'*1072)  # red first page row
            f.write(b'\x55\x55'*1072*1356)
            f.write(b'\xe0\x07'*1072)  # green final page row
        Path('frame').write_text('1')
        if (Path(__file__).parent/'lose-link').exists():
            output('offline')
        for flag in ('delay-wake','lose-link'):
            for attempt in range(300):
                if not (Path(__file__).parent/flag).exists():
                    break
                time.sleep(.01)
        output('online '+epoch+' '+tab)
    if cmd=='quit':
        break
    if cmd=='tools -1':
        sys.exit(1)
    if cmd=='tools 0':
        output('sleep-set 15')
    if cmd=='tools 15':
        output('sleep-set 0')
