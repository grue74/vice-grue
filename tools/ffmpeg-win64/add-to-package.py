"""Make the "with ffmpeg" Windows zip from the plain one.

Copies the zip and adds bin/ffmpeg.exe (VICE looks for it there first) and
doc/ffmpeg/ (what it is, where its source is, licence texts). The plain zip is
not changed.

usage: python add-to-package.py plain.zip <work folder of build.sh>/dist with-ffmpeg.zip
"""
import os
import shutil
import sys
import zipfile

plain, dist, out = sys.argv[1:]
if os.path.exists(out):
    sys.exit(f'{out} exists already')

files = {'bin/ffmpeg.exe': 'ffmpeg.exe', 'doc/ffmpeg/FFMPEG-README.txt': 'FFMPEG-README.txt'}
for name in sorted(os.listdir(os.path.join(dist, 'licenses'))):
    files[f'doc/ffmpeg/licenses/{name}'] = f'licenses/{name}'
if len(files) < 9:
    sys.exit('licence texts are missing')

shutil.copyfile(plain, out)
with zipfile.ZipFile(out, 'a', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
    names = set(z.namelist())
    tops = {n.split('/')[0] for n in names}
    if len(tops) != 1:
        sys.exit(f'one top folder expected, not {tops}')
    top = tops.pop()
    for name, src in files.items():
        if f'{top}/{name}' in names:
            sys.exit(f'{name} is in the zip already')
        z.write(os.path.join(dist, src), f'{top}/{name}')
with zipfile.ZipFile(out) as z:
    if z.testzip() is not None:
        sys.exit('the new zip is broken')
print(out, os.path.getsize(out), 'bytes,', len(files), 'files added')
