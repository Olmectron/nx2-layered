"""A game started by the console itself, in place of a game installed on it, through kaiHEN's LayeredFS (an experiment): no port.

  python tools/layered.py make <name> [--title ..] [--version ..] [--author ..] [--icon <picture>] [--save <size> <journal>]
                                                               out/<name>.nro, and build/<name>_lfs/exefs (the game's
                                                               code and stubs), from build/<name>_nsp (made by nx2layered.py make)
  python tools/layered.py install <name> --sd <drive> | --ftp <host[:port]> [--ttx <host>] [--romfs]
                                  [--romfs-image <file>] [--layer <file>]
                                                               put on the card: /switch/nx2-layered/<name>.nro and
                                                               /nx2/<name>/exefs/; with --romfs, the game's files as well
                                                               (/nx2/<name>/romfs.bin, one file: the card is to be exFAT)
                                                               --romfs-image: a RomFS image of this computer as romfs.bin;
                                                               given more than once (base, then update...), the images are
                                                               combined into one romfs.bin, each over the ones before it
                                                               --layer: a second RomFS image as romfs.layer.bin, laid over
                                                               romfs.bin when the game's "Whole RomFS" setting is Yes
                                                               (the default; it takes a modified kaiHEN, and without one it
                                                               makes no difference)
                                                               Mods: loose files in /nx2/<name>/romfs/ go with the game too
  python tools/layered.py tools [--sd <drive> | --ftp <host[:port]>]
                                                               out/nx2-layered-restore.nro (Put back and restore saves) and
                                                               out/nx2-layered-options.nro (Donor options); with --sd or --ftp,
                                                               also put on the card in /switch/nx2-layered/ (install sends both)

The program (layered/launcher.c) shows the game's settings (Donor options' too), moves the game's code and files into
sdmc:/kaihen/contents/<donor>/, puts the game's saves (a slot of /nx2/<name>/) in the donor's, and asks the system to start the
donor. Nothing of the game is relinked or translated: it runs as on its console, its own graphics driver, shaders and all.
kaiHEN's LayeredFS serves code and files, not saves: the next start, or Put back and restore saves, swaps the saves back.
"""
import json
import re
import os
import shutil
import struct
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__))).replace('\\', '/')
sys.path.insert(0, f'{ROOT}/tools')
import devkit as B  # noqa: E402  (the compiler and its flags)

VERSION = '0.1.3'  # (nx2-layered's: its programs show it)
MODULES = ['rtld', 'main'] + [f'subsdk{k}' for k in range(10)] + ['sdk']


def work_of(name):
    work = f'{ROOT}/build/{name}_nsp'
    if not os.path.isfile(f'{work}/exefs/main'):
        sys.exit(f'{work}/exefs has no main: make the game first (python nx2layered.py make <dump> --name {name}).')
    info = json.load(open(f'{work}/info.json', encoding='utf-8')) if os.path.isfile(f'{work}/info.json') else {}
    return work, info


def title_id_of(work, info):
    if info.get('title_id'):
        return int(info['title_id'], 16)
    d = open(f'{work}/exefs/main.npdm', 'rb').read()
    aci = struct.unpack_from('<I', d, 0x70)[0]
    return struct.unpack_from('<Q', d, aci + 0x10)[0]


def size_of(text):
    """A size as given: bytes, or with K, M or G after it (16M)."""
    m = re.fullmatch(r'\s*(\d+)\s*([KMG]?)B?\s*', text, re.I)
    if not m:
        sys.exit(f'{text}: not a size (as 16M, 512K or a number of bytes)')
    return int(m.group(1)) << {'': 0, 'K': 10, 'M': 20, 'G': 30}[m.group(2).upper()]


def save_given(name, given=None):
    """The game's save size and journal given by hand (--save), or kept from an earlier make: [size, journal], or None."""
    path = f'{ROOT}/build/{name}_lfs/save.txt'
    if given:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        open(path, 'w').write(f'{given[0]} {given[1]}\n')
        return list(given)
    if os.path.isfile(path):
        parts = open(path).read().split()
        if len(parts) == 2:
            return [int(parts[0]), int(parts[1])]
    return None


def make(name, shown=None, save_size=None):
    """(What the homebrew menu shows: the game's own name, maker, version and icon, as its dump has them (an NSP always has them; a
    NUP container of the newer kind too), or what is given; the port's own way, tools/build.py.)"""
    work, info = work_of(name)
    shown = {k: v for k, v in (shown or {}).items() if v}
    title = title_id_of(work, info)
    # the kind: 1 a Switch game (compatibility mode); 2 a native Switch 2 game (04 id); 3 a Switch 2 Edition (a Switch game
    # enhanced for Switch 2: a 01 id that runs as 04); 4 a 32-bit Switch game. The launcher runs it in place of a game of the
    # fitting kind: a 32-bit game only in place of a 32-bit title with its address space (its main.npdm makes the process, and a
    # 64-bit one can't run 32-bit code), which is given as aspace (bits 1-3 of main.npdm's flags; lfs_donor.h).
    kind = 1 if not info.get('switch2') else 2 if (title >> 56) == 0x04 else 3
    display = shown.get('title') or info.get('title') or name
    d = open(f'{work}/exefs/main.npdm', 'rb').read()
    aspace = -1
    if d[:4] == b'META' and not d[0x0C] & 1:
        if info.get('switch2'):
            sys.exit(f'{name}: a 32-bit game of a Switch 2? Not a kind this tool knows.')
        kind, aspace = 4, (d[0x0C] >> 1) & 7
        print(f'{name}: a 32-bit game (address space {aspace}): it runs in place of a 32-bit Switch title only, with the same address space')
    # the game's code, and a stub for each module name it hasn't (the donor's of that name is then left out)
    lfs = f'{ROOT}/build/{name}_lfs/exefs'
    if os.path.isdir(lfs):
        shutil.rmtree(lfs)
    os.makedirs(lfs)
    have = [m for m in MODULES if os.path.isfile(f'{work}/exefs/{m}')]
    for m in have:
        shutil.copyfile(f'{work}/exefs/{m}', f'{lfs}/{m}')
    stubs = [m for m in MODULES if m not in have]
    for m in stubs:
        open(f'{lfs}/{m}.stub', 'wb').close()
    # the program: layered/launcher.c built for this game
    obj = f'{ROOT}/build/{name}_lfs'
    # the size of a user's save and of its journal the game asks for (its control data; 0 0 when the dump didn't say: then nothing
    # is checked): a title it runs in place of with less is warned of, and the automatic choices prefer one with enough
    save = [int(x) for x in info.get('save') or (0, 0)]
    # (given by hand with --save, for a dump without control data (a NUP of the kind without it): kept in build/<name>_lfs/save.txt
    # so that a later make keeps it. Without either, the program takes it from the game's saves on the card, or says it isn't known)
    given = save_given(name, save_size)
    if given:
        save = given
        print(f'the game\'s save, as given: {save[0] >> 10} KB, journal {save[1] >> 10} KB')
    elif save == [0, 0]:
        print('NOTE: the dump says nothing of the game\'s save size (no control data). The program takes it from the game\'s saves '
              'on the card if there are any, and else says it isn\'t known; give it with --save <size> <journal> (as 16M 8M) if you know it.')
    version = re.sub(r'[^0-9A-Za-z._ -]', '', str(info.get('version') or ''))[:15]  # (the version built in: its display version)
    cflags, _ = B.target_flags('switch2')
    elf = f'{obj}/launcher.elf'
    B.run([B.GCC, *B.ARCH, '-O2', '-Wall', *cflags, f'-DLFS_NAME="{name}"', f'-DLFS_DISPLAY="{display}"', f'-DLFS_TITLE=0x{title:016x}ull',
           f'-DLFS_KIND={kind}', f'-DLFS_ASPACE={aspace}', f'-DLFS_SAVE={save[0]}ull', f'-DLFS_VERSION="{version}"', f'-DLFS_JOURNAL={save[1]}ull', f'{ROOT}/layered/launcher.c', '-o', elf, f'-specs={B.DKP}/libounce/switch.specs', f'-L{B.DKP}/libounce/lib', '-lnx'])
    open(f'{obj}/direct.txt', 'w', encoding='utf-8').write(f'{title:016x} {kind} {display}\nsave {save[0]} {save[1]}\naspace {aspace}\n')  # (for Donor options)
    nacp = f'{obj}/launcher.nacp'
    named = shown.get('title') or info.get('title') or name
    maker = shown.get('author') or info.get('author')
    author = f'{maker} (nx2-layered)' if maker else 'nx2-layered'
    B.run([f'{B.DKP}/tools/bin/nacptool', '--create', named, author, shown.get('version') or info.get('version') or '0.1', nacp])
    icon = shown.get('icon') or (f'{work}/{info["icon"]}' if info.get('icon') else None)
    if icon and os.path.isfile(icon):  # (made the JPEG of 256 by 256 the homebrew menu shows, as a port's is: tools/icon.py)
        import icon as icons
        open(f'{obj}/icon.jpg', 'wb').write(icons.fit(icon))
        icon = f'{obj}/icon.jpg'
    os.makedirs(f'{ROOT}/out', exist_ok=True)
    nro = f'{ROOT}/out/{name}.nro'
    B.run([f'{B.DKP}/tools/bin/elf2nro', elf, nro, f'--nacp={nacp}'] + ([f'--icon={icon}'] if icon and os.path.isfile(icon) else []))
    print(f'{nro}: {os.path.getsize(nro) >> 10} KB, "{named}"{", with its icon" if icon and os.path.isfile(icon) else ""}; a {["", "Switch", "Switch 2", "Switch 2 Edition", "32-bit Switch"][kind]} game, {title:016x}')
    print(f'{lfs}: {len(have)} modules ({", ".join(have)}), {sum(os.path.getsize(f"{lfs}/{m}") for m in have) >> 20} MB; '
          f'{len(stubs)} stubs')


def probe(name):
    """EXPERIMENT: a tiny module of the game's own (layered/probe.c) built into a spare subsdk slot of build/<name>_lfs/exefs. Run
    in a game started through LayeredFS, it asks kaiHEN whether the game's process reaches the SD card (the way to send its saves
    there instead of into the installed game's), and writes what it got to sdmc:/nx2/<name>/lfs-probe.txt. It writes that
    one file and touches nothing else. make the game first; then install and run it, and read the file back."""
    if not os.path.isfile(f'{ROOT}/layered/probe.c'):
        sys.exit('the probe (layered/probe.c) isn\'t in this copy: it is an internal experiment, not part of the published tool.')
    lfs = f'{ROOT}/build/{name}_lfs/exefs'
    if not os.path.isdir(lfs):
        sys.exit(f'{name}: make it first (python tools/layered.py make {name})')
    slot = next((f'subsdk{k}' for k in range(10) if not os.path.isfile(f'{lfs}/subsdk{k}')), None)
    if not slot:
        sys.exit(f'{name}: no spare subsdk slot for the probe (it has subsdk0..subsdk9)')
    cflags, _ = B.target_flags('switch2')
    obj = f'{ROOT}/build/{name}_lfs/probe.o'
    B.run([B.GCC, '-c', '-O2', '-Wall', '-fPIC', '-ffreestanding', '-fvisibility=hidden', '-fno-asynchronous-unwind-tables', *B.ARCH, *cflags,
           f'-DLFS_PROBE_NAME="{name}"'] + (['-DLFS_PROBE_SLEEP'] if os.environ.get('LFS_PROBE_SLEEP') else []) + (['-DLFS_PROBE_SAVE_ONLY'] if os.environ.get('LFS_PROBE_SAVE_ONLY') else []) + [f'{ROOT}/layered/probe.c', '-o', obj])
    elf = f'{ROOT}/build/{name}_lfs/probe.elf'
    B.run([B.GCC, *B.ARCH, '-shared', '-nostartfiles', '-Wl,-init=lfs_probe_init', '-T', f'{B.DKP}/libnx/switch.ld', '-Wl,-z,text', '-Wl,-z,now',
           '-Wl,--hash-style=sysv', '-Wl,--build-id=sha1', '-Wl,--exclude-libs,ALL', '-o', elf, obj, f'{ROOT}/guest/crt.s', f'-L{B.DKP}/libounce/lib', '-lnx'])
    B.run([f'{B.DKP}/tools/bin/elf2nso', elf, f'{lfs}/{slot}'])
    stub = f'{lfs}/{slot}.stub'
    if os.path.isfile(stub):
        os.remove(stub)  # (the slot is the probe's now, not left out)
    print(f'{lfs}/{slot}: the SD-card probe, {os.path.getsize(f"{lfs}/{slot}") >> 10} KB. Install and run the game; read '
          f'/nx2/{name}/lfs-probe.txt back. Build again (make {name}) to take it out.')


def romfs_file_count(path):
    """How many files a RomFS image has (its tables only are read), or None if it can't be read."""
    import mmap
    import romfs as romfs_tool
    try:
        with open(path, 'rb') as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            return len(romfs_tool.files(mm))
    except (OSError, ValueError, struct.error):
        return None


# Past this many files a romfs.bin needs the whole RomFS: stock kaiHEN lays a romfs.bin over the title's one range per file,
# and a game of 186,000 files doesn't fit its view. The game's "Whole RomFS" setting on the console (Yes by default) puts
# romfs.whole beside it, which a modified kaiHEN serves as the whole RomFS; stock kaiHEN ignores it.
WHOLE_OVER = 10000


def install(name, sd, ftp, ttx, romfs, images=(), layer=None):
    """(images: RomFS images of this computer sent as the game's romfs.bin, in place of the one made from its dump; several
    are combined into one (tools/romfs.py merge: each one's files over the ones before it of the same path, a game's update
    over its base), made as it is sent, so no combined copy is written here. layer: a second RomFS image, sent apart as
    romfs.layer.bin, which a modified kaiHEN lays over a whole romfs.bin (a game's update kept apart from its base, say), when
    the game's "Whole RomFS" setting on the console is Yes, its default.)"""
    work, info = work_of(name)
    images = list(images or ())
    for given in images + ([layer] if layer else []):
        if not os.path.isfile(given):
            sys.exit(f'{given} isn\'t there')
    lfs = f'{ROOT}/build/{name}_lfs/exefs'
    nro = f'{ROOT}/out/{name}.nro'
    if not os.path.isfile(nro) or not os.path.isdir(lfs):
        sys.exit(f'{name}: make it first (python tools/layered.py make {name})')
    home = f'/nx2/{name}'
    files = [(nro, f'/switch/nx2-layered/{name}.nro')] + [(f'{lfs}/{n}', f'{home}/exefs/{n}') for n in sorted(os.listdir(lfs))]
    direct = f'{ROOT}/build/{name}_lfs/direct.txt'
    if os.path.isfile(direct):
        files.append((direct, f'{home}/direct.txt'))
    files += build_tools()  # (Put back and restore saves, and Donor options: the same for every game)
    if sd:
        root = sd.rstrip('/\\') + '/'
        for state in ('nx2/.layered', 'nx2-relink/.layered'):
            if os.path.exists(f'{root}{state}'):
                sys.exit(f'{root}{state} is there: a game is in a donor\'s place. Open Put back and restore saves on the console first.')
        for src, dst in files:
            os.makedirs(os.path.dirname(root + dst.lstrip('/')), exist_ok=True)
            shutil.copyfile(src, root + dst.lstrip('/'))
            print(f'  {dst}')
    else:
        import ftplib
        host, _, port = ftp.partition(':')
        f = ftplib.FTP()
        f.connect(host, int(port or 5000), timeout=120)
        f.login()
        for top in ('/nx2', '/nx2-relink'):
            try:
                there = [n.rsplit('/', 1)[-1] for n in f.nlst(top)]
            except ftplib.error_perm:
                there = []
            if '.layered' in there:
                sys.exit(f'{top}/.layered is there: a game is in a donor\'s place. Open Put back and restore saves on the console first.')
        for d in ['/switch', '/switch/nx2-layered', '/nx2', home, f'{home}/exefs']:
            try:
                f.mkd(d)
            except ftplib.error_perm:
                pass
        for src, dst in files:
            with open(src, 'rb') as s:
                f.storbinary(f'STOR {dst}', s)
            print(f'  {dst}')
        f.quit()
    import nup as container

    def put_image(src, dst):
        to = (sd.rstrip('/\\') + dst) if sd else f'ttx://{ttx}{dst}' if ttx else f'ftp://{ftp}{dst}'
        if sd:
            shutil.copyfile(src, to)
            return os.path.getsize(to) == os.path.getsize(src)
        with open(src, 'rb') as f:
            return container.send(f, os.path.getsize(src), to, lambda _=None: None)  # (FTP calls it with each block sent)
    ok, count = True, None
    if layer:
        print(f'the layer, {layer}: {home}/romfs.layer.bin')
        ok = put_image(layer, f'{home}/romfs.layer.bin')
    if len(images) > 1:
        import romfs as romfs_tool
        to = (sd.rstrip('/\\') + home + '/romfs.bin') if sd else f'ttx://{ttx}{home}/romfs.bin' if ttx else f'ftp://{ftp}{home}/romfs.bin'
        print(f'the game\'s files: {len(images)} RomFS images combined into one, each over the ones before it')
        combined = romfs_tool.merged(images)
        count = len(combined)
        ok = container.send_image(container.RomFS(combined), to, parts=False) and ok
    elif images:
        count = romfs_file_count(images[0])
        print(f'the game\'s files, {images[0]} ({count if count is not None else "?"} files): {home}/romfs.bin')
        ok = put_image(images[0], f'{home}/romfs.bin') and ok
    elif romfs:
        if info.get('switch2'):
            import game2
            to = (sd.rstrip('/\\') + home + '/romfs.bin') if sd else f'ttx://{ttx}{home}/romfs.bin' if ttx else f'ftp://{ftp}{home}/romfs.bin'
            ok = container.send_image(game2.image_of(info, print), to, parts=False) and ok
        else:
            src = f'{work}/romfs.bin'
            if not os.path.isfile(src):
                sys.exit(f'{src} isn\'t there')
            count = romfs_file_count(src)
            ok = put_image(src, f'{home}/romfs.bin') and ok
    else:
        print(f'the game\'s files are not sent (--romfs): {home}/romfs.bin is to be there already, one file (a port\'s install made it so)')
        if not layer:
            return
    if (images or romfs) and (count or 0) > WHOLE_OVER:
        print(f'NOTE: {count} files: past about {WHOLE_OVER}, a game starts with its own files only through the whole RomFS: its '
              '"Whole RomFS" setting on the console (Yes by default) and a modified kaiHEN. Stock kaiHEN runs it without them.')
    print('done' if ok else 'the game\'s files did NOT arrive right')


# The two programs that go with the direct programs, in /switch/nx2-layered/ too: Put back and restore saves (layered/restore.c)
# and Donor options (layered/options.c). Each is the same for every game; `install` sends both with a game.
# (their titles begin with "(": the homebrew menu sorts by title, and that comes before digits and letters, so the two are always
# first in the folder. A name beginning with "." would hide them: the menu skips such files)
TOOLS = {'nx2-layered-restore': ('restore.c', '(nx2-layered) Put back and restore saves', 'r'),
         'nx2-layered-options': ('options.c', '(nx2-layered) Donor options', 'g')}


def tool_icon(to, what):
    """A tool's icon, on the direct programs' colours: two arrows round ('r'), or a gear ('g'). Pillow; none without it."""
    try:
        from PIL import Image, ImageDraw
    except ImportError:
        return None
    import math
    im = Image.new('RGB', (256, 256), (18, 22, 30))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((20, 20, 236, 236), 44, fill=(32, 39, 53))
    teal = (0, 212, 182)
    if what == 'r':
        d.arc((62, 62, 194, 194), 200, 340, fill=teal, width=18)
        d.arc((62, 62, 194, 194), 20, 160, fill=teal, width=18)
        d.polygon([(186, 92), (214, 128), (166, 124)], fill=teal)   # (the arrows' heads)
        d.polygon([(70, 164), (42, 128), (90, 132)], fill=teal)
    else:
        teeth = []
        for k in range(16):  # (eight teeth: the outline goes out and in)
            r = 92 if k % 2 == 0 else 70
            for j in (-1, 1):
                a = math.radians(k * 22.5 + j * 9)
                teeth.append((128 + r * math.cos(a), 128 + r * math.sin(a)))
        d.polygon(teeth, fill=teal)
        d.ellipse((96, 96, 160, 160), fill=(32, 39, 53))
    im.save(to, quality=92)
    return to


def build_tools():
    nros = []
    cflags, _ = B.target_flags('switch2')
    for name, (src, shown, mark) in TOOLS.items():
        obj = f'{ROOT}/build/{name}'
        os.makedirs(obj, exist_ok=True)
        elf = f'{obj}/{name}.elf'
        B.run([B.GCC, *B.ARCH, '-O2', '-Wall', *cflags, f'{ROOT}/layered/{src}', '-o', elf, f'-specs={B.DKP}/libounce/switch.specs',
               f'-L{B.DKP}/libounce/lib', '-lnx'])
        nacp = f'{obj}/{name}.nacp'
        B.run([f'{B.DKP}/tools/bin/nacptool', '--create', shown, 'nx2-layered', VERSION, nacp])
        icon = tool_icon(f'{obj}/icon.jpg', mark)
        os.makedirs(f'{ROOT}/out', exist_ok=True)
        nro = f'{ROOT}/out/{name}.nro'
        B.run([f'{B.DKP}/tools/bin/elf2nro', elf, nro, f'--nacp={nacp}'] + ([f'--icon={icon}'] if icon else []))
        print(f'{nro}: {os.path.getsize(nro) >> 10} KB, "{shown}"')
        nros.append((nro, f'/switch/nx2-layered/{name}.nro'))
    return nros


def send(files, sd=None, ftp=None):
    """Files (local, card path; or bytes, card path) put on the card: on its drive, or over FTP."""
    if sd:
        for src, dst in files:
            to = sd.rstrip('/\\') + dst
            os.makedirs(os.path.dirname(to), exist_ok=True)
            if isinstance(src, bytes):
                open(to, 'wb').write(src)
            else:
                shutil.copyfile(src, to)
            print(f'  {dst}')
    elif ftp:
        import ftplib
        import io
        host, _, port = ftp.partition(':')
        f = ftplib.FTP()
        f.connect(host, int(port or 5000), timeout=120)
        f.login()
        made = set()
        for _, dst in files:
            parts = dst.strip('/').split('/')[:-1]
            for k in range(1, len(parts) + 1):
                d = '/' + '/'.join(parts[:k])
                if d not in made:
                    made.add(d)
                    try:
                        f.mkd(d)
                    except ftplib.error_perm:
                        pass
        for src, dst in files:
            with (io.BytesIO(src) if isinstance(src, bytes) else open(src, 'rb')) as s:
                f.storbinary(f'STOR {dst}', s)
            print(f'  {dst}')
        f.quit()


def tools(sd=None, ftp=None):
    send(build_tools(), sd, ftp)


def main():
    a = sys.argv[1:]

    def opt(flag):
        if flag in a:
            i = a.index(flag)
            v = a[i + 1]
            del a[i:i + 2]
            return v
        return None
    if len(a) >= 2 and a[0] == 'make':
        shown = {k: opt(f'--{k}') for k in ('title', 'version', 'author', 'icon')}
        save_size = None
        if '--save' in a:
            i = a.index('--save')
            if len(a) < i + 3:
                sys.exit('--save <size> <journal>, as --save 16M 8M')
            save_size = (size_of(a[i + 1]), size_of(a[i + 2]))
            del a[i:i + 3]
        make(a[1], shown, save_size)
    elif a and a[0] in ('tools', 'restore', 'options'):
        tools(opt('--sd'), opt('--ftp'))
    elif len(a) >= 2 and a[0] == 'probe':
        probe(a[1])
    elif len(a) >= 2 and a[0] == 'install':
        sd, ftp, ttx = opt('--sd'), opt('--ftp'), opt('--ttx')
        images = []
        while '--romfs-image' in a:
            images.append(opt('--romfs-image'))
        layer = opt('--layer')
        romfs = '--romfs' in a
        if bool(sd) == bool(ftp):
            sys.exit(__doc__)
        install(a[1], sd, ftp, ttx, romfs, images, layer)
    else:
        sys.exit(__doc__)


if __name__ == '__main__':
    main()
