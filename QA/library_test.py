"""Build the library tests and run them in a disposable, isolated bookcase."""
import os
import pathlib
import subprocess
import sys
import tempfile
import time


def pdf(path, count):
    """Simple vector pages with known sizes in points and a cyan background."""
    kids = ' '.join(f'{n + 4} 0 R' for n in range(count))
    stream = '0 0.8 1 rg 0 0 500 500 re f\n'
    objects = ['<< /Type /Catalog /Pages 2 0 R >>',
               f'<< /Type /Pages /Kids [{kids}] /Count {count} >>',
               f'<< /Length {len(stream)} >>\nstream\n{stream}endstream']
    for n in range(count):
        size = ('240 300', '300 240', '150 225')[n % 3]
        objects.append(f'<< /Type /Page /Parent 2 0 R /MediaBox [0 0 {size}] '
                       '/Resources << >> /Contents 3 0 R >>')
    with path.open('xb') as f:
        f.write(b'%PDF-1.4\n')
        offsets = []
        for i, obj in enumerate(objects, 1):
            offsets.append(f.tell())
            f.write(f'{i} 0 obj\n{obj}\nendobj\n'.encode())
        xref, size = f.tell(), len(objects) + 1
        f.write(f'xref\n0 {size}\n0000000000 65535 f \n'.encode())
        for offset in offsets:
            f.write(f'{offset:010d} 00000 n \n'.encode())
        f.write(f'trailer\n<< /Size {size} /Root 1 0 R >>\nstartxref\n{xref}\n%%EOF\n'.encode())


root = pathlib.Path(__file__).resolve().parents[1]
qt = root / 'sdk' / 'clang64'
llvm = next(p for p in (root / 'sdk').glob('llvm-mingw-*') if p.is_dir()) / 'bin'
app = root.parent / 'v2.0.0-alpha1' / '{app}'
env = dict(os.environ, PATH=os.pathsep.join([str(app), str(llvm), os.environ['PATH']]),
           QT_PLUGIN_PATH=str(app), QT_QPA_PLATFORM='windows', QT_FORCE_STDERR_LOGGING='1',
           QT_QPA_PLATFORM_PLUGIN_PATH=str(app / 'platforms'))
inc = qt / 'include' / 'qt6'
build = root / 'build' / 'library-test'
build.mkdir(parents=True, exist_ok=True)
flags = ('-std=c++20 -Wall -Wextra -Werror -O2 -DQT_NO_DEBUG '
         '-DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -fno-exceptions -fno-rtti -Wl,-s').split()
with tempfile.TemporaryDirectory(dir=build, prefix='') as directory:
    work = pathlib.Path(directory)
    exe = work / 'library_test.exe'
    subprocess.run([llvm / 'clang++.exe', *flags, f'-isystem{inc}', f'-isystem{inc / "QtCore"}',
                    f'-isystem{inc / "QtGui"}', 'QA/library_test.cpp', f'-L{qt / "lib"}',
                    '-lQt6Gui', '-lQt6Core', '-o', exe], cwd=root, env=env, check=True)
    pdf(work / '原稿.pdf', 3)
    pdf(work / 'long.pdf', 349)
    stale = work / 'C' / '.pendot' / 'work' / 'unfinished'
    # Age a whole staging directory as well as the individual file tested in C++.
    stale.mkdir(parents=True)
    (stale / 'partial').write_bytes(b'old')
    os.utime(stale, (time.time() - 7200,) * 2)
    (work / 'outside').mkdir()
    for link in ('scan-link', 'trash-link'):
        subprocess.run(['cmd.exe', '/d', '/c', 'mklink', '/j', link, 'outside'], cwd=work,
                       stdout=subprocess.DEVNULL, check=True)
    sys.exit(subprocess.run([exe], cwd=work, env=env, timeout=90).returncode)
