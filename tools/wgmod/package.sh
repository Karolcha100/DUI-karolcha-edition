#!/bin/sh
# Build one current Windows package with the shipped INI settings.
set -eu
cd "$(dirname "$0")"
sh build.sh
python3 - <<'PY'
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED

build = Path('build')
config = Path('wgmod.ini').read_bytes()
with ZipFile(build / 'wgmod.zip', 'w', ZIP_DEFLATED, compresslevel=9) as package:
    package.write(build / 'version.dll', 'version.dll')
    package.writestr('wgmod.ini', config)
with ZipFile(build / 'wgmod.zip') as package:
    assert package.testzip() is None
    assert package.read('version.dll') == (build / 'version.dll').read_bytes()
    assert package.read('wgmod.ini') == config
print(f'packaged {build.resolve() / "wgmod.zip"}')
PY
