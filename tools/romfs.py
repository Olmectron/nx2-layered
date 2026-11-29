"""The files of a RomFS image, by name; and RomFS images combined into one.

  python tools/romfs.py <romfs.bin> [text]       the files (those whose path has the text in it), with their sizes
  python tools/romfs.py merge <to> <image> <image> [...]
                                                 the images combined into one RomFS image, by path: each image's files over the
                                                 ones before it of the same path (a game's update over its base), the rest kept.
                                                 <to>: a file, or a console (ftp://host:port/<path>, ttx://host/<path>)

merged(paths) gives the combined image's files as tools/nup.py's RomFS takes them (it rebuilds the tables, and reads each file's
bytes from its image as the new image is sent): nothing is unpacked, and nothing but the new image is written.

files(image) gives (path, offset in the image, size) of every file. The image's header: 64 bit words; the directory table is at
[3] (size [4]), the file table at [7] (size [8]), the files' data at [9]. A directory entry: parent, sibling, first child
directory, first file, hash link, name length, name. A file entry: parent, sibling, data offset (64), size (64), hash link, name
length, name. 0xFFFFFFFF ends a chain.
"""
import struct
import sys


def files(mm):
    head = struct.unpack_from('<10Q', mm, 0)
    dirs, dirs_size, ftab, ftab_size, data = head[3], head[4], head[7], head[8], head[9]
    out = []
    stack = [(0, '')]
    while stack:
        at, path = stack.pop()
        if at + 24 > dirs_size:
            continue
        parent, sibling, child, first, link, n = struct.unpack_from('<6I', mm, dirs + at)
        name = bytes(mm[dirs + at + 24:dirs + at + 24 + n]).decode('utf-8', 'replace')
        here = f'{path}/{name}' if name else path
        if sibling != 0xFFFFFFFF:
            stack.append((sibling, path))
        if child != 0xFFFFFFFF:
            stack.append((child, here))
        f = first
        while f != 0xFFFFFFFF and f + 32 <= ftab_size:
            fparent, fsibling, offset, size, flink, fn = struct.unpack_from('<IIQQII', mm, ftab + f)
            fname = bytes(mm[ftab + f + 32:ftab + f + 32 + fn]).decode('utf-8', 'replace')
            out.append((f'{here}/{fname}', data + offset, size))
            f = fsibling
    return out


CHUNK = 8 << 20  # (bytes read from an image at a time, as the combined image is sent)


def merged(paths, say=print):
    """The RomFS images at paths combined: {path ("a/b.bin"): (size, a function that gives the file's bytes in pieces)}, as
    tools/nup.py's RomFS takes them. A later image's file stands over an earlier image's of the same path; files are only added
    or replaced, never removed (as an update over its base, or kaiHEN's LayeredFS). Each image is read from its own file, which
    stays open while the result is used."""
    import mmap
    out = {}
    for k, path in enumerate(paths):
        f = open(path, 'rb')
        with mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as mm:
            listing = files(mm)
        replaced = sum(1 for p, _, _ in listing if p.lstrip('/') in out)

        def pieces(at, size, f=f, path=path):
            done = 0
            while done < size:
                f.seek(at + done)
                piece = f.read(min(CHUNK, size - done))
                if not piece:
                    raise SystemExit(f'{path}: it ends before a file of it does')
                done += len(piece)
                yield piece
        for p, at, size in listing:
            out[p.lstrip('/')] = (size, lambda at=at, size=size, pieces=pieces: pieces(at, size))
        say(f'  {path}: {len(listing)} files' + (f', {replaced} of them over the images before it' if k else ''))
    return out


def merge(to, paths):
    """The images combined, written to a file or sent to a console (tools/nup.py's send_image). True if all of it arrived."""
    import nup
    files_in = merged(paths)
    print(f'combined: {len(files_in)} files')
    return nup.send_image(nup.RomFS(files_in), to, parts=False)


def main():
    import collections
    import mmap
    import os
    if len(sys.argv) >= 5 and sys.argv[1] == 'merge':
        sys.exit(0 if merge(sys.argv[2], sys.argv[3:]) else 1)
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    with open(sys.argv[1], 'rb') as f:
        mm = mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ)
        listing = files(mm)
        want = sys.argv[2].lower() if len(sys.argv) > 2 else None
        kinds = collections.Counter()
        for path, at, size in sorted(listing):
            kinds[os.path.splitext(path)[1].lower()] += size
            if want and want in path.lower():
                print(f'{size:12d}  {path}')
        print(f'{len(listing)} files; by ending (MB): ' + ', '.join(f'{k or "(none)"} {v >> 20}' for k, v in kinds.most_common(14)))


if __name__ == '__main__':
    main()
