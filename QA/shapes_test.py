"""Build and run the standalone geometry checks with the plugin's local SDK."""
import os
import pathlib
import subprocess
import sys

root = pathlib.Path(__file__).resolve().parents[1]
qt = root / 'sdk' / 'clang64'
llvm = next(p for p in (root / 'sdk').glob('llvm-mingw-*') if p.is_dir()) / 'bin'
app = root.parent / 'v2.0.0-alpha1' / '{app}'
env = dict(os.environ, PATH=os.pathsep.join([str(app), str(llvm), os.environ['PATH']]))
inc = qt / 'include' / 'qt6'
exe = root / 'build' / 'shapes_test.exe'
exe.parent.mkdir(exist_ok=True)
flags = ('-std=c++20 -Wall -Wextra -Werror -O2 -DQT_NO_DEBUG '
         '-DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -fno-exceptions -fno-rtti -Wl,-s').split()
subprocess.run([llvm / 'clang++.exe', *flags, f'-isystem{inc}', f'-isystem{inc / "QtCore"}',
                f'-isystem{inc / "QtGui"}', 'QA/shapes_test.cpp', f'-L{qt / "lib"}',
                '-lQt6Gui', '-lQt6Core', '-o', exe], cwd=root, env=env, check=True)
sys.exit(subprocess.run([exe], cwd=root, env=env).returncode)
