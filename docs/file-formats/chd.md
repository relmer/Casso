# MAME CHD hard disk images

Casso opens a hard disk in a MAME CHD file in Casso Explorer and in the
emulator's hard disks, from the format in MAME's `chd.cpp` and
`chdcodec.cpp`. The disk is opened by its content, as a `.hdv` is: a Sider
partition table in sector 1 makes it a Sider drive with partitions, and any
other disk is a volume of blocks, such as ProDOS or HFS.

## Read

- Version 5 only.
- Codecs: `none`, `zlib`, `zstd`, `lzma`, `huff` and `flac`.
  Compressed and uncompressed maps, with the CRC-16 of each hunk and of the
  map. A hunk can be a copy of another hunk in the file.
- Declined: a file with a parent CHD, CD-ROM files (`cdzl`, `cdzs`, `cdlz`,
  `cdfl`), LaserDisc files (`avhu`), and a disk over 4 GB, since the disk
  is unpacked in memory.

## Drives

- A Sider card takes a Sider drive: 256-byte units, a Sider drive's size,
  and a `GDDD` of 612 cylinders, 2 or 4 heads and 32 sectors of 256 bytes,
  or a Sider partition table when there is no `GDDD`.
- Any other hard disk (SCSI, ProFile) takes a disk of 512-byte units.

## Write

Casso writes version 5: the `zlib` codec, copies of a repeated hunk, hunks that don't compress stored as they are, the hunk
size, unit size and metadata of the file read, and both SHA-1s. A new file
has 4096-byte hunks and a `GDDD` entry. `chdman verify` checks the file.