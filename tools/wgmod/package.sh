#!/bin/sh
# Build one current Windows package with the shipped INI settings.
set -eu
cd "$(dirname "$0")"
sh build.sh
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

build = Path('build')
files = {'version.dll': build / 'version.dll', 'dui.dll': build / 'dui.dll', 'dui.ini': Path('dui.ini'),
         'INSTALL.txt': Path('INSTALL.txt'), 'DEV-README.txt': Path('DEV-README.txt'), 'LICENSE.txt': Path('../../LICENSE'),
         'NotoSans-OFL.txt': Path('NotoSans-OFL.txt')}
files |= {f'sounds/{p.name}': p for p in sorted(Path('sounds').glob('*.wav'))}
# Every sound dui.ini names comes along.
for line in files['dui.ini'].read_text().splitlines():
    key, _, value = line.partition('=')
    if value.startswith('sounds/') and not key.startswith(';'):
        assert value in files, f'{value} is not in tools/wgmod/sounds'
with ZipFile(build / 'dui.zip', 'w', ZIP_DEFLATED, compresslevel=9) as package:
    for name, path in files.items():
        package.write(path, name)
with ZipFile(build / 'dui.zip') as package:
    assert package.testzip() is None
    assert sorted(package.namelist()) == sorted(files)
    for name, path in files.items():
        assert package.read(name) == path.read_bytes()
print(f'packaged {build.resolve() / "dui.zip"}')
PY
