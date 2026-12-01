# LMFS 1.0 — LumaOS File System Specification

Status: **final for LumaOS 5.0** (format version 1.0). Everything below is what `tools/mkfs.lmfs` writes, what `kernel/fs/lmfs/` reads and writes,
and what the independent checker `tools/lmfscheck.py` verifies (`tests/day83_test_lmfsspec.py`). The long design diary is `doc/lmfs.txt`; if the two disagree, this document wins.

All multi-byte integers are **little-endian**. A *sector* is 512 bytes, a *block* is 1024 bytes (2 sectors; `LMFS_BLOCK_SIZE` = 1024). An inode is `LMFS_INODE_SIZE` = 64 bytes and a directory entry `LMFS_DIRENT_SIZE` = 64 bytes. All LBAs in this document are **relative to the start of the volume**
(sector 0 of the volume is not sector 0 of the disk — the volume can be embedded anywhere: `IDE3` starts at disk LBA 100000, `RAM0` is an image copied from the CD into RAM).

## 1. Volume layout

| Volume LBA | Content | Size |
|---|---|---|
| 0 | reserved (boot sector slot, unused) | 1 sector |
| 1 | **superblock** | 1 sector |
| 2 | **inode bitmap** (`inode_bitmap_lba`) | ⌈⌈inode_count/8⌉/512⌉ sectors |
| `data_bitmap_lba` = 2 + inode bitmap sectors | **data bitmap** | ⌈⌈data_block_count/8⌉/512⌉ sectors |
| `inode_table_lba` = data_bitmap_lba + data bitmap sectors | **inode table** | ⌈inode_count × 64 / 512⌉ sectors |
| `data_area_lba` = inode_table_lba + inode table sectors, **rounded up to an even number** | **data area** | `data_block_count` blocks |

The rounding makes every data block start on a 1024-byte boundary. Data block *n* (n ≥ 1) occupies volume sectors `data_area_lba + 2n … data_area_lba + 2n + 1`.
`inode_table_lba` and `data_area_lba` are **not stored**; a driver computes them from the superblock exactly as above.
`data_block_count` = ⌊(total_sectors − data_area_lba) × 512 / 1024⌋ (mkfs iterates because the data bitmap size depends on it).

## 2. Superblock (volume LBA 1, 512 bytes)

| Offset | Size | Field | Value / meaning |
|---|---|---|---|
| 0 | 4 | `magic` | `0x4C4D4653` (ASCII "LMFS" read as a big-endian number; on disk the bytes are `53 46 4D 4C`) |
| 4 | 2 | `version_major` | 1. A driver must refuse a different major version |
| 6 | 2 | `version_minor` | 0. Only new optional features; not checked |
| 8 | 4 | `inode_count` | number of inodes |
| 12 | 4 | `data_block_count` | number of data blocks (block numbers 0 … count−1; block 0 is reserved) |
| 16 | 4 | `inode_bitmap_lba` | 2 |
| 20 | 4 | `data_bitmap_lba` | see §1 |
| 24 | 4 | `feature_compat` | 0 in 1.0; unknown bits may be ignored |
| 28 | 4 | `feature_incompat` | 0 in 1.0; **any unknown bit → refuse to mount** |
| 32 | 4 | `feature_ro_compat` | 0 in 1.0; unknown bits → mount read-only |
| 36 | 476 | reserved | zero |

**Mount rules** (`lmfs_mount`): fail if the magic differs, `version_major` ≠ 1, `feature_incompat` ≠ 0, `inode_count` or `data_block_count` is 0,
`inode_bitmap_lba` ≤ 1, or `data_bitmap_lba` ≤ `inode_bitmap_lba`.

## 3. Bitmaps

One bit per object: bit *i* is bit `i & 7` (0 = least significant) of byte `i >> 3` of the bitmap. 1 = allocated, 0 = free.
Bits at or beyond `inode_count` / `data_block_count` (padding in the last sector) are 0 and never used.
Allocation is first-fit: the lowest-numbered clear bit is taken. **Block 0 is permanently marked allocated** and is never given to a file (see §6).

Invariants (checked by `lmfscheck.py` and the kernel's `fsck`): a data-bitmap bit is set ⇔ block 0, or the block is referenced by exactly one inode (as content or as an index block);
an inode-bitmap bit is set ⇔ the inode is reachable from the root directory; unreachable inodes have `type` = 0.

## 4. Inode (64 bytes, in the inode table: inode *n* at byte `n × 64`)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 4 | `file_size` | files: size in bytes. Directories: number of blocks × 1024 |
| 4 | 4 | `created_time` | always 0 in 5.0 (no RTC driver) |
| 8 | 1 | `type` | 0 = free, 1 = file, 2 = directory |
| 9 | 3 | reserved | zero |
| 12 | 32 | `direct[8]` | block numbers of the first 8 blocks; 0 = none |
| 44 | 4 | `indirect1` | block number of an *index block*: 256 × uint32 block numbers (0 = none); 0 = none |
| 48 | 4 | `indirect2` | **reserved, must be 0** (never implemented in 1.0) |
| 52 | 12 | reserved | zero |

**Inode 0 is the root directory.** Inode numbers are 0 … `inode_count`−1.
Content blocks are, in order, the non-zero entries of `direct[0..7]` followed by the non-zero entries of the index block. A file with *s* bytes uses ⌈s/1024⌉ content blocks
(plus the index block if it needs more than 8). The block-pointer value **0 means "no block"**; that is why block 0 is reserved.

## 5. Directories

A directory's content blocks are arrays of 64-byte entries (16 per block). A directory uses **direct blocks only** (at most 8 blocks = 128 entries including `.` and `..`).

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 4 | `inode_num` | target inode |
| 4 | 1 | `used` | 1 = in use, 0 = free slot (never created or deleted) |
| 5 | 1 | `name_len` | characters in `name`, 1 … 55 |
| 6 | 2 | reserved | zero |
| 8 | 56 | `name` | NUL-terminated, at most 55 characters (`LMFS_NAME_MAX`); no `/`; case-sensitive |

Every directory contains `.` (itself) and `..` (its parent; the root's parent is the root) as its first two entries. Names are unique inside a directory.
Deleting an entry clears `used`; the slot is reused by the next create. Paths use `/` and are resolved component by component from a start inode (the shell supplies the volume root or the current directory).

## 6. Reserved values and limits

* **Block 0** is the "no block" sentinel and never holds data; **inode 0** is the root and is never free.
* Maximum file size: (8 + 256) × 1024 = **270 336 bytes** (direct + indirect1).
* Maximum directory size: **128 entries** (8 blocks); `rmdir` only removes empty directories (only `.` and `..`); the volume root cannot be removed.
* Name length ≤ 55; there is no separate path-length limit beyond the caller's buffers.
* Volume size: up to 2³² blocks by the format; the shipped tools default to 2880 sectors (1.44 MB) and 256 inodes; `fsck` handles ≤ 256 K blocks / 64 K inodes.
* Timestamps, permissions, owners, links, symlinks, journal: **not in 1.0**.

## 7. Operations and write ordering

* **create**: allocate an inode (write the inode with its type first, then set the inode-bitmap bit), then add a directory entry in the parent.
* **write**: frees the file's old blocks, allocates new ones (block bitmap bit, then data), updates `direct`/`indirect1`/`file_size`.
* **mkdir**: allocate inode + one block containing `.`/`..`, set `file_size` = 1024, add the entry in the parent.
* **delete / rmdir**: free the content blocks and the index block, clear the inode (`type` = 0) and its bitmap bit, then clear the parent entry's `used`.
* **rename**: rewrite the entry (same directory) or move the entry (different directory); the inode is unchanged.
There is no journal: an interruption between two steps can leave a leaked block or orphan inode (`fsck` reports it; the volume stays mountable). The driver keeps a write-through bitmap cache (RAM0 and IDE3 behave the same).

## 8. Compatibility and evolution

* A 1.x driver must accept any 1.y volume whose `feature_incompat` is 0; it must refuse 2.x.
* New features set a bit in one of the three feature words; unknown `feature_incompat` → refuse; unknown `feature_ro_compat` → read-only; unknown `feature_compat` → ignore.
* Where LMFS lives in LumaOS 5.0: `RAM0` (system volume, `BOOT/LMFS.IMG` on the CD, copied to RAM at 0x600000, writable, lost at reboot) and `IDE3` (the hard-disk image at disk LBA 100000).
  `CD0` is ISO 9660 (`doc/iso9660-eltorito.md`), not LMFS.

## 9. Tools

* `tools/mkfs.lmfs -o IMG [--sectors N] [--inodes N] [--add HOST[:NAME]]` creates a volume (root directory only; `--add` pre-installs files into the root, up to 14).
* `tools/lmfscheck.py IMG [--offset SECTORS] [--ls] [--cat PATH]` verifies every rule above and lists / reads files without the kernel.
* In the OS: `fsck` (kernel `lmfs_fsck`) performs the same consistency checks on a mounted volume.
