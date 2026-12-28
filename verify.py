"""Build and rehearse the standalone installation without connecting a Kobo or HA."""
import os
import sys
import subprocess
from build import DEFAULT,HERE

def check(*args):
    subprocess.run([sys.executable,'-B',*args],cwd=HERE,check=True)

if __name__=='__main__':
    if not os.environ.get('CHROME'):
        raise SystemExit('Set CHROME to the desktop Chrome executable for the private pipe test.')
    check('tests/translations.py')
    check('tests/battery_report_test.py')
    check('build.py')
    check('tests/arm.py',DEFAULT/'package/private.so')
    check('tests/qt.py')
    check('tests/web.py')
    check('tests/standard.py')
    check('tests/usb.py')
    check('design/test_preview.py')
    print('Offline verification passed. No device installation or physical sleep test.')
