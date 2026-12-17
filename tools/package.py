"""Packs the release zip: dist/Radiance-<version>.zip.

Everything goes into the game folder (the mod is client side only): the Greeneye Loader (dbgcore.dll),
greeneye/radiance/ (the release DLL from build.bat and mod.json), the readme and the license. radiance.ini is
not in the zip: it is built into the DLL, which writes it on first start, so an update never resets the player's
settings. Run build.bat first, then: python -I tools/package.py
"""
import json
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
# the released loader build (GREENEYE_LOADER), else GreeneyeLoader\bin's, which may be a later unreleased build
LOADER = os.environ.get('GREENEYE_LOADER') or os.path.join(ROOT, '..', 'GreeneyeLoader', 'bin', 'dbgcore.dll')
MOD = 'greeneye/radiance/'

version = json.load(open(os.path.join(ROOT, 'mod.json')))['version']
dll = os.path.join(ROOT, 'bin', 'loader', 'radiance.dll')
code = open(dll, 'rb').read()
# the dev build's test aids (the effect survey, the controller log, the test cursor file)
for mark in (b'vfxdump', b'dev: pad nav', 'cursor'.encode('utf-16-le')):
    if mark in code:
        sys.exit('bin\\loader holds a dev build; run build.bat')
sources = [os.path.join(ROOT, 'src', f) for f in os.listdir(os.path.join(ROOT, 'src'))] + [os.path.join(ROOT, 'radiance.ini')]
if os.path.getmtime(dll) < max(os.path.getmtime(f) for f in sources):
    sys.exit('bin\\loader\\radiance.dll is older than the source; run build.bat')
if version.encode() not in code:
    sys.exit('the DLL does not carry version %s; run build.bat' % version)
ini_bytes = open(os.path.join(ROOT, 'radiance.ini'), 'rb').read()
if ini_bytes not in code:
    sys.exit('the DLL does not carry radiance.ini as it is now; run build.bat')
ini = ini_bytes.decode('utf-8')
readme = open(os.path.join(ROOT, 'dist', 'README.txt'), encoding='utf-8').read()
if version not in readme.splitlines()[0]:
    sys.exit('dist/README.txt names another version than %s' % version)
defaults = {'Enabled': 'true', 'Color': '255, 137, 88', 'Intensity': '1.0', 'Radius': '45', 'Language': 'auto',
            'ToggleLight': 'F8, NoPad', 'OpenMenu': 'Alt+F8, Pad:LB+Left',
            'Area': 'true', 'AreaInFlight': 'false', 'DuskToDawn': 'false', 'Height': '1.3'}
for key, value in defaults.items():
    found = re.search(r'^%s=(.*)$' % key, ini, re.M)
    if not found or found.group(1).strip() != value:
        sys.exit('radiance.ini does not hold the default %s=%s' % (key, value))
files = [
    (LOADER, 'dbgcore.dll'),
    (dll, MOD + 'radiance.dll'),
    (os.path.join(ROOT, 'mod.json'), MOD + 'mod.json'),
    (os.path.join(ROOT, 'dist', 'README.txt'), 'README.txt'),
    (os.path.join(ROOT, 'LICENSE'), 'LICENSE'),
]
# greeneye/linux/: the Linux guide and the chain example (GreeneyeLoader/tools/linux_files.py)
sys.path.insert(0, os.path.join(ROOT, '..', 'GreeneyeLoader', 'tools'))
import linux_files  # noqa: E402
files += linux_files.entries()
out = os.path.join(ROOT, 'dist', f'Radiance-{version}.zip')
with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED) as z:
    for src, arc in files:
        z.write(src, arc)
print(out, os.path.getsize(out), 'bytes,', len(files), 'files')
