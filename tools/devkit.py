"""devkitPro and ounce-devkit, for the small programs of nx2-layered (tools/layered.py): where the compiler is, how it is run, and
the flags of a Switch 2 homebrew program. (The same as tools/build.py's, without the rest of a port's build.)"""
import os
import subprocess
import sys

# (the variable may hold a path of msys's, which this Python can't open: the first place that has the compiler's folder)
DKP = next((d for d in (os.environ.get('DEVKITPRO', '').replace('\\', '/'), 'C:/devkitPro', '/opt/devkitpro')
            if d and os.path.isdir(f'{d}/devkitA64')), 'C:/devkitPro')
BIN = f'{DKP}/devkitA64/bin'
GCC = f'{BIN}/aarch64-none-elf-gcc'
ARCH = ['-march=armv8-a+crc+crypto', '-mtune=cortex-a57', '-mtp=soft', '-fPIE']


def run(cmd, cwd=None):
    env = dict(os.environ, DEVKITPRO=DKP, DEVKITA64=f'{DKP}/devkitA64',
               PATH=os.pathsep.join([BIN, f'{DKP}/tools/bin', os.environ.get('PATH', '')]))
    r = subprocess.run(cmd, cwd=cwd, env=env, capture_output=True, text=True)
    if r.returncode:
        sys.exit(f'FAILED: {" ".join(cmd)}\n{r.stdout}{r.stderr}')
    return r.stdout + r.stderr


def missing():
    """What of the toolchain isn't installed: a list of (what, how to get it)."""
    out = []
    if not os.path.isfile(GCC + ('.exe' if os.name == 'nt' else '')):
        out.append(('devkitPro (devkitA64)', 'https://devkitpro.org/wiki/Getting_Started'))
    if not os.path.isfile(f'{DKP}/libounce/switch2_rules'):
        out.append(('ounce-devkit (libounce)', 'https://github.com/ouncebrew/ounce-devkit  (sh install.sh, in devkitPro\'s msys2 shell)'))
    return out


def target_flags(target='switch2'):
    if missing():
        sys.exit('This needs ' + ' and '.join(w for w, _ in missing()) + ':\n' + '\n'.join(f'  {h}' for _, h in missing()))
    return (['-D__SWITCH__', '-D__SWITCH2__', f'-I{DKP}/libounce/include', f'-I{DKP}/portlibs/switch2/include'],
            [f'-specs={DKP}/libounce/switch.specs', f'-L{DKP}/libounce/lib', '-lnx'])
