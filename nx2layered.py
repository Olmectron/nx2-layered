"""nx2-layered: a game you own, run by a Switch 2 itself in place of a title installed on it, through kaiHEN's LayeredFS.
EXPERIMENTAL. Nothing of the game is changed: its own code and files are put on the card as they are, with a small program that
has kaiHEN serve them in place of an installed title (the "donor") and starts that title.

  python nx2layered.py                             the window (all of what follows, in one place)
  python nx2layered.py setup                       what this needs, and whether it is installed
  python nx2layered.py make <dump> [options]       the game's code and files from its dump, and its program (out/<name>.nro)
  python nx2layered.py install <name> --sd <drive> | --ftp <host[:port]> [--ttx <host>] [--no-romfs]
                                                   put a made game on the card (and Donor options and Put back and restore saves)
  python nx2layered.py remake [<name> ...] [--sd <drive> | --ftp <host[:port]>]
                                                   the programs only, made again from what make left in build/ (no dump
                                                   opened): every game made, or the ones named; with --sd or --ftp only the
                                                   programs are put on the card (and the two below), not the game's files
  python nx2layered.py tools [--sd <drive> | --ftp <host[:port]>]
                                                   build (and put on the card) only Donor options and Put back and restore saves

  <dump>: a Switch 2 game's NUP or its unpacked folder, or a Switch game's NSP or game card dump (XCI), opened with your
  console's keys.
  make's options:
      --name <name>          its folder on the card, /nx2/<name>/ (else from the dump's file name)
      --update <file>        its update (NUP or NSP), built in: the game runs as updated whatever the console has installed
      --keys <prod.keys>     your console's keys, for an NSP or XCI (else ~/.switch/prod.keys)
      --program <title id>   which game, when the dump has more than one (a collection's game card: `make` lists them).
                             A game's update on the same card is built in.
      --title, --version, --author, --icon <picture>   what the homebrew menu shows (else the game's own)
      --sd <drive> | --ftp <host[:port]> [--ttx <host>] [--no-romfs]   put it on the card when made (install's options)

On the console (homebrew menu, folder nx2-layered): open the game's program; its settings show first (the title it runs in place
of, the save slot...), then + starts it. Needs kaiHEN 20261128.1 or later and an exFAT card. Read the README first: this moves your
installed games' saves around.
"""
import os
import re
import subprocess
import sys

ROOT = os.path.dirname(os.path.abspath(__file__)).replace('\\', '/')
sys.path.insert(0, f'{ROOT}/tools')
PY = sys.executable


def run(cmd):
    r = subprocess.run(cmd)
    if r.returncode:
        sys.exit(r.returncode)


def take(args, flag, default=None):
    if flag in args:
        i = args.index(flag)
        if i + 1 >= len(args):
            sys.exit(f'{flag} needs a value')
        v = args[i + 1]
        del args[i:i + 2]
        return v
    return default


def flag(args, name):
    if name in args:
        args.remove(name)
        return True
    return False


def slug(text):
    s = re.sub(r'[^a-z0-9]+', '-', text.lower()).strip('-')
    return s[:24].strip('-') or 'game'


def title_of(game):
    base = os.path.basename(os.path.normpath(game))
    return re.split(r'[\[\(]', os.path.splitext(base)[0] if os.path.isfile(game) else base)[0].strip() or 'game'


def program_name(game, program, keys):
    """One game's name, of the games on a card: what its control data says, else its title id."""
    r = subprocess.run([PY, f'{ROOT}/tools/nsp.py', game] + (['--keys', keys] if keys else []), capture_output=True, text=True)
    for line in r.stdout.splitlines():
        parts = line.split(None, 1)
        if len(parts) == 2 and re.fullmatch(r'[0-9a-fA-F]{16}', parts[0]) and int(parts[0], 16) & ~0xFFF == int(program, 16) & ~0xFFF:
            return parts[1].rsplit('(', 1)[0].strip() or program
    return program


def default_keys():
    k = os.path.expanduser('~/.switch/prod.keys')
    return k if os.path.isfile(k) else None


def missing(nsp=False, nup=False):
    """What isn't installed: (what, for what, how)."""
    import devkit
    out = [(w, 'building the programs', h) for w, h in devkit.missing()]
    mods = [('Cryptodome', 'pycryptodomex', 'a Switch game\'s NSP', nsp), ('zstandard', 'zstandard', 'a Switch 2 game\'s NUP', nup),
            ('lz4', 'lz4', 'a Switch 2 game\'s NUP', nup), ('PIL', 'pillow', 'the programs\' icons (optional)', False)]
    for mod, pkg, what, needed in mods:
        try:
            __import__(mod)
        except ImportError:
            if needed or not (nsp or nup):
                out.append((pkg, what, f'{PY} -m pip install {pkg}'))
    return out


def cmd_setup(args):
    gaps = missing()
    for what, for_what, how in gaps:
        print(f'MISSING {what} (for {for_what}):\n   {how}')
    print('everything is installed' if not gaps else '')
    keys = default_keys()
    print(f'keys: {"~/.switch/prod.keys is there" if keys else "no ~/.switch/prod.keys (needed for an NSP only; or give --keys)"}')


def cmd_make(args):
    update, keys, name, program = take(args, '--update'), take(args, '--keys'), take(args, '--name'), take(args, '--program')
    shown = [(k, take(args, k)) for k in ('--title', '--version', '--icon', '--author')]
    sd, ftp, ttx = take(args, '--sd'), take(args, '--ftp'), take(args, '--ttx')
    no_romfs = flag(args, '--no-romfs')
    if len(args) != 1 or (sd and ftp):
        sys.exit(__doc__)
    game = args[0]
    if not os.path.exists(game):
        sys.exit(f'{game} isn\'t there.')
    two = game.lower().endswith('.nup') or os.path.isdir(game)
    gaps = [g for g in missing(nsp=not two, nup=two) if 'optional' not in g[1]]
    if gaps:
        for what, for_what, how in gaps:
            print(f'MISSING {what} (for {for_what}):\n   {how}')
        sys.exit(1)
    if not two and not (keys or default_keys()):
        sys.exit('A Switch game\'s NSP is opened with your console\'s keys: prod.keys at ~/.switch/prod.keys, or given with --keys.')
    if program and not name and not two:  # (one game of several on a card: named after it, not after the card)
        name = program_name(game, program, keys)
    name = slug(name or title_of(game))
    work = f'{ROOT}/build/{name}_nsp'
    steps = 3 if (sd or ftp) else 2
    print(f'[1/{steps}] {name}: the game\'s code{"" if no_romfs else " and files"}, from its dump')
    if two:
        run([PY, f'{ROOT}/tools/game2.py', 'port', game, work] + (['--update', update] if update else []))
    else:
        run([PY, f'{ROOT}/tools/nsp.py', game, work] + ([] if no_romfs else ['--romfs']) + (['--update', update] if update else []) +
            (['--program', program] if program else []) +
            (['--keys', keys] if keys else []))
    print(f'[2/{steps}] {name}: its program')
    run([PY, f'{ROOT}/tools/layered.py', 'make', name] + [x for k, v in shown if v for x in (k, v)])
    if sd or ftp:
        print(f'[3/{steps}] {name}: put on the card')
        run([PY, f'{ROOT}/tools/layered.py', 'install', name] + (['--sd', sd] if sd else ['--ftp', ftp]) + (['--ttx', ttx] if ttx else []) +
            ([] if no_romfs else ['--romfs']))
        print(f'{name}: done. Open it from the homebrew menu, folder "nx2-layered".')
    else:
        print(f'{name}: done. To put it on a card:  python nx2layered.py install {name} --sd <drive>')


def cmd_install(args):
    sd, ftp, ttx = take(args, '--sd'), take(args, '--ftp'), take(args, '--ttx')
    no_romfs = flag(args, '--no-romfs')
    if len(args) != 1 or bool(sd) == bool(ftp):
        sys.exit(__doc__)
    run([PY, f'{ROOT}/tools/layered.py', 'install', args[0]] + (['--sd', sd] if sd else ['--ftp', ftp]) + (['--ttx', ttx] if ttx else []) +
        ([] if no_romfs else ['--romfs']))


def made():
    """The games made here (build/<name>_nsp with their code): their names."""
    top = f'{ROOT}/build'
    return sorted(d[:-4] for d in os.listdir(top) if d.endswith('_nsp') and os.path.isfile(f'{top}/{d}/exefs/main')) if os.path.isdir(top) else []


def cmd_remake(args):
    sd, ftp = take(args, '--sd'), take(args, '--ftp')
    if sd and ftp:
        sys.exit(__doc__)
    names = args or made()
    if not names:
        sys.exit('No game is made here yet: python nx2layered.py make <dump> first.')
    unknown = [n for n in names if n not in made()]
    if unknown:
        sys.exit(f'Not made here: {", ".join(unknown)} (made: {", ".join(made()) or "none"})')
    for k, name in enumerate(names, 1):
        print(f'[{k}/{len(names)}] {name}: its program')
        run([PY, f'{ROOT}/tools/layered.py', 'make', name])
    if sd or ftp:
        import layered
        files = []
        for name in names:
            files.append((f'{ROOT}/out/{name}.nro', f'/switch/nx2-layered/{name}.nro'))
            if os.path.isfile(f'{ROOT}/build/{name}_lfs/direct.txt'):
                files.append((f'{ROOT}/build/{name}_lfs/direct.txt', f'/nx2/{name}/direct.txt'))
        files += layered.build_tools()
        layered.send(files, sd, ftp)
        print(f'done: {len(names)} program(s) on the card, and the two tools')
    else:
        print(f'done: {len(names)} program(s) in out/. To put them on a card: python nx2layered.py remake --sd <drive> (or --ftp <host>)')


def cmd_tools(args):
    sd, ftp = take(args, '--sd'), take(args, '--ftp')
    if args or (sd and ftp):
        sys.exit(__doc__)
    run([PY, f'{ROOT}/tools/layered.py', 'tools'] + (['--sd', sd] if sd else ['--ftp', ftp] if ftp else []))


def main():
    a = sys.argv[1:]
    cmds = {'setup': cmd_setup, 'make': cmd_make, 'install': cmd_install, 'remake': cmd_remake, 'tools': cmd_tools}
    if not a or a[0] == 'gui':  # (nothing after it: the window, tools/gui_layered.py)
        import gui_layered
        return gui_layered.main()
    if a[0] not in cmds:
        sys.exit(__doc__)
    cmds[a[0]](a[1:])


if __name__ == '__main__':
    main()
