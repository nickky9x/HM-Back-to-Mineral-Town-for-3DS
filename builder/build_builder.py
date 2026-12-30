#!/usr/bin/env python3
"""Builds dist/HM-Back-to-Mineral-Town-Builder.exe from builder.pyw (PyInstaller; for the system it runs on). It
carries the build scripts and the sources, and nothing of the game.

usage: python builder/build_builder.py      (needs: pip install pyinstaller)
"""
import ast, glob, os, shutil, subprocess, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAME = 'HM-Back-to-Mineral-Town-Builder'


def script_imports():
    """what the scripts import of the standard library: PyInstaller only sees builder.pyw's own"""
    mods = set()
    for path in [os.path.join(ROOT, 'build.py')] + [p for d in ('tools', '3ds', '3ds/lang') for p in glob.glob(os.path.join(ROOT, d, '*.py'))]:
        with open(path, encoding='utf-8') as f:
            for node in ast.walk(ast.parse(f.read(), path)):
                if isinstance(node, ast.Import):
                    mods.update(a.name for a in node.names)
                elif isinstance(node, ast.ImportFrom) and node.module and not node.level:
                    mods.add(node.module)
    return sorted(m for m in mods if m.split('.')[0] in sys.stdlib_module_names)


def main():
    work = os.path.join(ROOT, 'build', 'builder')
    src = os.path.join(work, 'src')
    shutil.rmtree(work, ignore_errors=True)
    skip = shutil.ignore_patterns('__pycache__', 'tests', 'blender', '*.exe')
    for d in ('tools', 'runtime', '3ds'):
        shutil.copytree(os.path.join(ROOT, d), os.path.join(src, d), ignore=skip)
    os.makedirs(os.path.join(src, 'dist-template', 'launcher-assets'))
    os.makedirs(os.path.join(src, 'builder'))
    icon = os.path.join('dist-template', 'launcher-assets', 'icon.ico')
    for f in ('build.py', 'LICENSE', icon, os.path.join('builder', 'VERSION')):
        shutil.copy2(os.path.join(ROOT, f), os.path.join(src, f))
    with open(os.path.join(ROOT, 'builder', 'VERSION')) as f:
        version = f.read().strip()
    nums = tuple((list(map(int, version.split('.'))) + [0, 0, 0])[:4])
    info = [('CompanyName', 'nickky9x'), ('FileDescription', 'Builder of HM Back to Mineral Town for 3DS'), ('FileVersion', version),
            ('InternalName', NAME), ('LegalCopyright', 'MIT License'), ('OriginalFilename', NAME + '.exe'),
            ('ProductName', 'HM Back to Mineral Town for 3DS'), ('ProductVersion', version)]
    path = os.path.join(work, 'version.txt')
    with open(path, 'w', encoding='utf-8') as f:
        f.write('VSVersionInfo(ffi=FixedFileInfo(filevers=%r, prodvers=%r, mask=0x3f, flags=0x0, OS=0x40004, fileType=0x1, subtype=0x0, '
                'date=(0, 0)), kids=[StringFileInfo([StringTable("040904B0", [%s])]), VarFileInfo([VarStruct("Translation", [1033, 1200])])])\n'
                % (nums, nums, ', '.join('StringStruct(%r, %r)' % kv for kv in info)))
    hidden = [a for m in script_imports() for a in ('--hidden-import', m)]
    subprocess.check_call([sys.executable, '-m', 'PyInstaller', '--noconfirm', '--onefile', '--windowed', '--name', NAME, *hidden,
                           *(['--version-file', path, '--icon', os.path.join(ROOT, icon)] if os.name == 'nt' else []),
                           '--add-data', src + os.pathsep + 'src', '--distpath', os.path.join(ROOT, 'dist'), '--workpath', work,
                           '--specpath', work, os.path.join(ROOT, 'builder', 'builder.pyw')])
    print('built', os.path.join(ROOT, 'dist', NAME))


if __name__ == '__main__':
    main()
