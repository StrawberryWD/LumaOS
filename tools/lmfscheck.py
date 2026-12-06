#!/usr/bin/env python3
"""tools/lmfscheck.py - LumaOS 5.0 (Day 83): an independent LMFS 1.0 checker written straight from doc/lmfs-spec.md.

    python3 tools/lmfscheck.py IMAGE [--offset SECTORS] [--ls] [--cat PATH]

IMAGE is a raw file; the LMFS volume starts at sector OFFSET (default 0; the hard-disk image keeps IDE3 at 100000).
It shares no code with the kernel or with mkfs.lmfs - if all three agree on a volume, the spec describes the format.
Exit status 0 = consistent, 1 = problems found (printed), 2 = not an LMFS volume.
"""
import argparse, struct, sys

SECTOR, BLOCK, INODE, DIRENT = 512, 1024, 64, 64
MAGIC = 0x4C4D4653
FREE, FILE, DIR = 0, 1, 2
NAME_MAX = 55


class Volume:
    def __init__(self, data, offset_sectors=0):
        self.d = memoryview(data)[offset_sectors * SECTOR:]      # zero-copy: works on multi-GB images too (mmap)
        sb = self.d[SECTOR:2 * SECTOR]
        if len(sb) < SECTOR:
            raise ValueError("image too short for a superblock")
        (self.magic, self.vmaj, self.vmin, self.inode_count, self.block_count,
         self.ib_lba, self.db_lba, self.f_compat, self.f_incompat, self.f_ro) = struct.unpack_from("<IHHIIIIIII", sb, 0)
        if self.magic != MAGIC:
            raise ValueError("bad magic 0x%08x" % self.magic)
        ceil = lambda a, b: (a + b - 1) // b
        self.ib_sectors = ceil(ceil(self.inode_count, 8), SECTOR)
        self.db_sectors = ceil(ceil(self.block_count, 8), SECTOR)
        self.it_lba = self.db_lba + self.db_sectors
        raw = self.it_lba + ceil(self.inode_count * INODE, SECTOR)
        self.data_lba = raw + (raw & 1)                      # rounded up to an even sector -> block aligned
        self.ibm = self.d[self.ib_lba * SECTOR:(self.ib_lba + self.ib_sectors) * SECTOR]
        self.dbm = self.d[self.db_lba * SECTOR:(self.db_lba + self.db_sectors) * SECTOR]

    @staticmethod
    def bit(bm, i): return (bm[i >> 3] >> (i & 7)) & 1

    def inode(self, n):
        o = self.it_lba * SECTOR + n * INODE
        size, ctime, typ = struct.unpack_from("<IIB", self.d, o)
        direct = struct.unpack_from("<8I", self.d, o + 12)
        ind1, ind2 = struct.unpack_from("<II", self.d, o + 44)
        return dict(size=size, type=typ, direct=list(direct), ind1=ind1, ind2=ind2)

    def block(self, b):
        o = (self.data_lba + b * 2) * SECTOR
        return self.d[o:o + BLOCK]

    def blocks_of(self, ino):
        """data blocks holding the content (in order) + the index blocks themselves"""
        content = [b for b in ino["direct"] if b]
        index = []
        if ino["ind1"]:
            index.append(ino["ind1"])
            content += [b for b in struct.unpack("<256I", self.block(ino["ind1"])) if b]
        return content, index

    def dirents(self, ino):
        out = []
        content, _ = self.blocks_of(ino)
        for b in content:
            blk = self.block(b)
            for i in range(BLOCK // DIRENT):
                inum, used, nlen = struct.unpack_from("<IBB", blk, i * DIRENT)
                if used:
                    name = bytes(blk[i * DIRENT + 8:i * DIRENT + 8 + 56]).split(b"\0")[0].decode("latin-1")
                    out.append((name, inum, nlen))
        return out

    def read(self, ino):
        content, _ = self.blocks_of(ino)
        return b"".join(self.block(b) for b in content)[:ino["size"]]

    def lookup(self, path):
        n = 0
        for part in [p for p in path.split("/") if p]:
            ino = self.inode(n)
            if ino["type"] != DIR: return None
            hit = [i for (nm, i, _) in self.dirents(ino) if nm == part]
            if not hit: return None
            n = hit[0]
        return n


def check(v):
    errs = []
    E = errs.append
    if v.vmaj != 1: E("version_major %d != 1" % v.vmaj)
    if v.f_incompat: E("unknown feature_incompat 0x%x" % v.f_incompat)
    if not (v.ib_lba == 2 and v.db_lba == v.ib_lba + v.ib_sectors): E("bitmap layout unexpected: ib=%d db=%d" % (v.ib_lba, v.db_lba))
    if (v.data_lba + v.block_count * 2) * SECTOR > len(v.d): E("volume extends past the end of the image")
    refs = {}                      # block -> owner inode
    seen_inodes, stats = set(), dict(files=0, dirs=0, blocks=0)

    def claim(b, n, what):
        if not (1 <= b < v.block_count): E("inode %d: %s block %d out of range" % (n, what, b)); return
        if b in refs: E("block %d used twice (inodes %d and %d)" % (b, refs[b], n))
        refs[b] = n

    def walk(n, parent, path):
        if n in seen_inodes: E("inode %d reachable twice (%s)" % (n, path)); return
        if not (0 <= n < v.inode_count): E("%s: inode %d out of range" % (path, n)); return
        seen_inodes.add(n)
        ino = v.inode(n)
        if ino["type"] not in (FILE, DIR): E("%s: inode %d has type %d" % (path, n, ino["type"])); return
        if ino["ind2"]: E("%s: indirect2 must be 0 in LMFS 1.0" % path)
        content, index = v.blocks_of(ino)
        for b in content: claim(b, n, "data")
        for b in index: claim(b, n, "index")
        if ino["type"] == FILE:
            stats["files"] += 1
            if len(content) != (ino["size"] + BLOCK - 1) // BLOCK: E("%s: size %d but %d blocks" % (path, ino["size"], len(content)))
            return
        stats["dirs"] += 1
        if ino["size"] != len(content) * BLOCK: E("%s: dir size %d but %d blocks" % (path, ino["size"], len(content)))
        if ino["ind1"] or any(ino["direct"][len(content):]): E("%s: dir uses indirect blocks / has holes" % path)
        names = {}
        for (nm, i, nlen) in v.dirents(ino):
            if nlen != len(nm) or not nm or len(nm) > NAME_MAX or "/" in nm: E("%s: bad name %r (len %d)" % (path, nm, nlen))
            if nm in names: E("%s: duplicate name %r" % (path, nm))
            names[nm] = i
        if names.get(".") != n: E("%s: '.' does not point to itself" % path)
        if names.get("..") != parent: E("%s: '..' does not point to the parent" % path)
        for nm, i in names.items():
            if nm not in (".", ".."): walk(i, n, path.rstrip("/") + "/" + nm)

    walk(0, 0, "/")
    refs0 = set(refs)
    for b in range(v.block_count):
        want = 1 if (b == 0 or b in refs0) else 0
        if v.bit(v.dbm, b) != want:
            E("data bitmap bit %d is %d, expected %d" % (b, v.bit(v.dbm, b), want))
    for i in range(v.inode_count):
        want = 1 if i in seen_inodes else 0
        if v.bit(v.ibm, i) != want: E("inode bitmap bit %d is %d, expected %d" % (i, v.bit(v.ibm, i), want))
        if not want and v.inode(i)["type"] != FREE: E("unreachable inode %d has type %d" % (i, v.inode(i)["type"]))
    stats["blocks"] = len(refs0)
    return errs, stats


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("image"); ap.add_argument("--offset", type=int, default=0)
    ap.add_argument("--ls", action="store_true"); ap.add_argument("--cat")
    a = ap.parse_args()
    try:
        import mmap
        _f = open(a.image, "rb")
        v = Volume(mmap.mmap(_f.fileno(), 0, access=mmap.ACCESS_READ), a.offset)
    except ValueError as e:
        print("not an LMFS volume:", e); return 2
    if a.cat:
        n = v.lookup(a.cat)
        if n is None: print("no such file"); return 1
        sys.stdout.buffer.write(v.read(v.inode(n))); return 0
    errs, st = check(v)
    if a.ls:
        def ls(n, path):
            for nm, i, _ in v.dirents(v.inode(n)):
                if nm in (".", ".."): continue
                ino = v.inode(i); print("%s%s%s" % (path, nm, "/" if ino["type"] == DIR else "  (%d)" % ino["size"]))
                if ino["type"] == DIR: ls(i, path + nm + "/")
        ls(0, "/")
    print("LMFS %d.%d: %d inodes, %d data blocks; %d files, %d dirs, %d blocks in use" % (v.vmaj, v.vmin, v.inode_count, v.block_count, st["files"], st["dirs"], st["blocks"]))
    for e in errs: print("ERROR:", e)
    print("consistent" if not errs else "%d problem(s)" % len(errs))
    return 1 if errs else 0


if __name__ == "__main__":
    sys.exit(main())
