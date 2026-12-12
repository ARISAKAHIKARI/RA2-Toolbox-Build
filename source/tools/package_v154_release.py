#!/usr/bin/env python3
"""Assemble v1.0.54 from verified, matched CI output and pinned stable Full."""
import argparse, hashlib, json, shutil, zipfile
from pathlib import Path
from verify_windows_outputs import verify, read_release_version

VERSION = '1.0.54'
BASE_SHA = '3ad2344aca653250372861cf37da6fa2d5190363bd080a0319291d476e6b0552'
BINARIES = ('RA2Toolbox.exe', 'GameRuntime.dll', 'GameRuntimeHost32.exe', 'WebView2Loader.dll')

def sha(data):
    return hashlib.sha256(data).hexdigest()

def unpack(archive, dest):
    with zipfile.ZipFile(archive) as z:
        assert z.testzip() is None
        assert len(set(z.namelist())) == len(z.namelist())
        for n in z.namelist():
            p = Path(n)
            assert not p.is_absolute() and '..' not in p.parts and '\\' not in n and ':' not in n
        z.extractall(dest)

def pack(src, target):
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for p in sorted(src.rglob('*')):
            if p.is_file():
                z.write(p, p.relative_to(src).as_posix())
    with zipfile.ZipFile(target) as z:
        assert z.testzip() is None

def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--input', type=Path, required=True)
    p.add_argument('--base', type=Path, required=True)
    p.add_argument('--out', type=Path, required=True)
    p.add_argument('--commit', required=True)
    a = p.parse_args()
    assert read_release_version() == ('1.0.54.0', VERSION)
    assert sha(a.base.read_bytes()) == BASE_SHA
    incoming = a.input / f'RA2Toolbox-{VERSION}-{a.commit[:7]}-x64-Update.zip'
    assert incoming.is_file()
    expected, filename = (a.input/'SHA256.txt').read_text().split()
    assert filename == incoming.name and sha(incoming.read_bytes()) == expected
    stage = a.out.parent / 'staging-v154'
    assert not stage.exists()
    update, full = stage/'update', stage/'full'
    unpack(incoming, update)
    unpack(a.base, full)
    identity = json.loads((update/'UPDATE_BUILD_IDENTITY.json').read_text())
    assert identity['commit'] == a.commit and identity['version'] == VERSION and identity['file_version'] == '1.0.54.0'
    assert identity['crossbit_abi_verified'] and identity['focused_regression_passed'] and identity['windows_output_verification_passed']
    for n, rec in identity['files'].items():
        data = (update/n).read_bytes()
        assert len(data) == rec['bytes'] and sha(data) == rec['sha256']
    assert set(BINARIES).issubset(identity['files'])
    _, errors = verify(update, host_arch='x64', webview2=True)
    assert not errors, errors
    roots = list(full.rglob('RA2Toolbox.exe'))
    assert len(roots) == 1, roots
    root = roots[0].parent
    for n in ('CONSOLE_COMPILE.json','UPDATE_VALIDATION.txt','UPDATE_SHA256_MANIFEST.json','BUILD_COMMIT.txt','UPDATE_BUILD_IDENTITY.json','RELEASE_NOTES.md'):
        (root/n).unlink(missing_ok=True)
    (update/'BUILD_COMMIT.txt').write_text(a.commit+'\n')
    shutil.copyfile(Path('packages/v1.0.54/RELEASE_NOTES.md'), update/'RELEASE_NOTES.md')
    for f in update.rglob('*'):
        if f.is_file():
            dst = root / f.relative_to(update)
            dst.parent.mkdir(parents=True, exist_ok=True)
            shutil.copyfile(f, dst)
            assert dst.read_bytes() == f.read_bytes()
    _, errors = verify(root, host_arch='x64', webview2=True)
    assert not errors, errors
    a.out.mkdir(parents=True, exist_ok=False)
    packages = []
    for kind, src in [('Full', full), ('Update', update)]:
        target = a.out/f'RA2Toolbox-{VERSION}-x64-{kind}.zip'
        pack(src,target)
        packages.append(target)
    (a.out/'SHA256SUMS.txt').write_text(''.join(f'{sha(p.read_bytes())}  {p.name}\n' for p in packages))
    print('Verified packages:', *(str(p) for p in packages))
if __name__ == '__main__':
    main()
