#!/usr/bin/env python3
"""build-package.py AROS_TREE COMPILER... OUT_DIR: assemble the r11 package.

AROS_TREE is the built AROS directory (bin/pc-x86_64/AROS), COMPILER the
command that compiles for x86_64 ABIv1."""
import hashlib, json, pathlib, shutil, subprocess, sys, tempfile, zipfile, zlib
here = pathlib.Path(__file__).resolve().parent
tree, compiler, out = pathlib.Path(sys.argv[1]), sys.argv[2:-1], pathlib.Path(sys.argv[-1])
name = 'VirGL-0.2.0-r11-aros-x86_64-abiv1-pc'
target = out / (name + '.zip')
if target.exists():
    sys.exit(f'{target} exists')
tests = tree / 'Developer/Debug/Tests/hidds/gfx'
with tempfile.TemporaryDirectory() as tmp:
    root = pathlib.Path(tmp) / name
    for d in ('Devs/Drivers', 'Tools', 'Host'):
        (root / d).mkdir(parents=True)
    drivers = {f: tree / 'Devs/Drivers' / f for f in ('virgl.hidd', 'virtiogfx.hidd')}
    crc = {}
    one = lambda b: '{ PRESENT, %d, 0x%08x }' % (len(b), zlib.crc32(b))
    for f, src in drivers.items():
        shutil.copy2(src, root / 'Devs/Drivers' / f)
        crc[f] = one((root / 'Devs/Drivers' / f).read_bytes())
    for f in ('virglglprobe', 'glcheck', 'glstress'):
        shutil.copy2(tests / f, root / 'Tools' / f)
    shutil.copy2(here / 'StressLoop', root / 'Tools/StressLoop')
    shutil.copy2(here / 'Host/run-qemu-linux.sh', root / 'Host')
    for f in ('Install', 'Rollback', 'README.txt', 'grub-entry.txt'):
        shutil.copy2(here / f, root / f)
    gen = pathlib.Path(tmp) / 'gen'
    gen.mkdir()
    sets = json.loads((here / 'systems.json').read_text())
    order = ('gallium.library', 'gl.library', 'gallium.hidd', 'softpipe.hidd', 'mesa3dgl26-3.library')
    rows = ', '.join('{ "%s", { %s } }' % (s['name'], ', '.join('{ PRESENT, %d, 0x%s }' % (s['files'][f]['size'], s['files'][f]['crc32']) for f in order)) for s in sets)
    (gen / 'package.h').write_text(''.join(f'#define PACKAGE_{f.split(".")[0].upper()} {c}\n' for f, c in crc.items()) + f'#define SYSTEMS {rows}\n')
    subprocess.run([*compiler, '-O2', '-Wall', '-Wno-pointer-sign', '-Werror', f'-I{gen}', str(here / 'Setup.c'), '-o', str(root / 'Setup')], check=True)
    files = sorted(p for p in root.rglob('*') if p.is_file())
    (root / 'SHA256SUMS').write_text(''.join(f'{hashlib.sha256(p.read_bytes()).hexdigest()}  {p.relative_to(root)}\n' for p in files))
    with zipfile.ZipFile(target, 'w', zipfile.ZIP_DEFLATED) as z:
        for p in sorted(root.rglob('*')):
            if p.is_file():
                z.write(p, f'{name}/{p.relative_to(root)}')
digest = hashlib.sha256(target.read_bytes()).hexdigest()
(out / (name + '.zip.sha256')).write_text(f'{digest}  {name}.zip\n')
print(digest, target)
