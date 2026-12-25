#!/usr/bin/env python3
"""
Pure-Python, cross-platform reader for LG/Hyundai encrypted Partclone-v1 Ext4 images.

Zero WSL, zero Linux CLI tools, zero Windows NTFS symlink privileges, and zero
multi-gigabyte temporary disk images required.

Algorithm matches LG's official firmware unpacker:
  1. Extract embedded Qt RCC resource `:decrypt/genesis.keystore` from user's own AppUpgrade.
  2. Parse keystore via LGUGetKeyData (RSA-2048 public-key PKCS#1 v1.5 decrypt -> 16-byte AES key).
  3. Decrypt arbitrary byte ranges via AES-128-ECB CTR-XOR (Cryptor_RandomXor).
  4. Map logical Ext4 blocks directly through Partclone v1 bitmap + CRC32 stride.
  5. Walk Ext4 directory trees, resolve extents / indirect blocks, and read files/symlinks/modes.
"""

from __future__ import annotations

import array
import hashlib
import os
import stat
import struct
from collections import OrderedDict
from pathlib import Path
from typing import Iterator

from cryptography.hazmat.primitives.ciphers import Cipher, algorithms, modes

LGU_FOOTER_SIZE = 0x4024
PARTCLONE_HEADER_SIZE = 4160
PARTCLONE_BITMAP_MAGIC = b"BiTmAgIc"
EXT4_SUPER_MAGIC = 0xEF53
EXT4_EXTENTS_FL = 0x80000
EXT4_EXTENT_MAGIC = 0xF30A

S_IFMT = 0o170000
S_IFDIR = 0o040000
S_IFREG = 0o100000
S_IFLNK = 0o120000


def md5_bytes(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def extract_keystore_from_appupgrade(
    appupgrade_path: Path, expected_size: int, expected_md5: str
) -> bytes:
    """Extract embedded `:decrypt/genesis.keystore` from the user's official AppUpgrade."""
    data = appupgrade_path.read_bytes()
    size_prefix = struct.pack(">I", expected_size)
    want_md5 = expected_md5.lower()
    pos = 0
    while True:
        idx = data.find(size_prefix, pos)
        if idx < 0:
            break
        start = idx + 4
        if start + expected_size <= len(data):
            cand = data[start : start + expected_size]
            if md5_bytes(cand) == want_md5:
                return cand
        pos = idx + 1
    raise RuntimeError(
        f"Could not locate keystore ({expected_size} bytes, md5={want_md5}) in {appupgrade_path}. "
        "Make sure you selected the official GENESIS_G80_2018_DIS_GCS folder."
    )


def derive_lgu_aes_key(keystore_bytes: bytes) -> bytes:
    """Replicate LGUGetKeyData: extract RSA ciphertext + public key and recover 16-byte AES key."""
    if len(keystore_bytes) < 0x10008:
        raise ValueError(f"Invalid keystore size: {len(keystore_bytes)}")

    s1 = struct.unpack_from("<i", keystore_bytes, 0)[0] % 0x78
    c_bytes = bytes(keystore_bytes[8 + s1 + i * (s1 + 4)] for i in range(0x200))

    s2 = struct.unpack_from("<i", keystore_bytes, 0x10000)[0] % 0x73
    k_bytes = bytes(keystore_bytes[0x10008 + s2 + i * (s2 + 4)] for i in range(0x206))

    modulus = int(k_bytes[:0x200].decode("ascii"), 16)
    exponent = int(k_bytes[0x200:0x206].decode("ascii"), 16)
    nbytes = (modulus.bit_length() + 7) // 8

    c_int = int.from_bytes(c_bytes[:nbytes], "big")
    m = pow(c_int, exponent, modulus).to_bytes(nbytes, "big")
    if len(m) < 11 or m[0] != 0x00 or m[1] not in (0x01, 0x02):
        raise RuntimeError("Invalid PKCS#1 v1.5 padding while recovering LGU AES key.")
    sep = m.index(b"\x00", 2)
    aes_key = m[sep + 1 :]
    if len(aes_key) != 16:
        raise RuntimeError(f"Unexpected AES key length: {len(aes_key)} (expected 16)")
    return aes_key


class LguEncryptedFile:
    """Random-access AES-128-ECB CTR-XOR decryptor matching DecryptToPIPE (Cryptor_RandomXor)."""

    def __init__(self, path: Path, aes_key: bytes):
        self.path = path
        self.aes_key = aes_key
        self._cipher = Cipher(algorithms.AES(aes_key), modes.ECB())
        self._fh = path.open("rb")
        self._fh.seek(0, os.SEEK_END)
        self.file_size = self._fh.tell()
        if self.file_size <= LGU_FOOTER_SIZE:
            self._fh.close()
            raise RuntimeError(f"Encrypted image too small: {self.file_size} bytes")
        self.payload_size = self.file_size - LGU_FOOTER_SIZE
        self._fh.seek(self.payload_size)
        footer_magic = self._fh.read(3)
        if footer_magic != b"TER":
            self._fh.close()
            raise RuntimeError(f"Invalid LGU footer magic {footer_magic!r} (expected b'TER')")

    def close(self) -> None:
        if self._fh and not self._fh.closed:
            self._fh.close()

    def __enter__(self) -> "LguEncryptedFile":
        return self

    def __exit__(self, *args) -> None:
        self.close()

    def read_at(self, offset: int, length: int) -> bytes:
        if length <= 0 or offset >= self.payload_size:
            return b""
        if offset + length > self.payload_size:
            length = self.payload_size - offset

        self._fh.seek(offset)
        ct = self._fh.read(length)
        actual_len = len(ct)
        if actual_len == 0:
            return b""

        start_blk = offset // 16
        end_blk = (offset + actual_len + 15) // 16
        # Build little-endian 32-bit counter blocks padded with 12 zero bytes
        ctr_buf = bytearray((end_blk - start_blk) * 16)
        pack_into = struct.pack_into
        for idx, blk in enumerate(range(start_blk, end_blk)):
            pack_into("<I", ctr_buf, idx * 16, blk & 0xFFFFFFFF)

        encryptor = self._cipher.encryptor()
        ks = encryptor.update(bytes(ctr_buf)) + encryptor.finalize()
        skip = offset & 15
        ks_slice = ks[skip : skip + actual_len]

        # Fast C-speed big-integer XOR (significantly faster than Python byte loop)
        pt_int = int.from_bytes(ct, "little") ^ int.from_bytes(ks_slice, "little")
        return pt_int.to_bytes(actual_len, "little")


class PartcloneV1Image:
    """Random-access block reader for Partclone v1 (0001) images backed by LguEncryptedFile."""

    def __init__(self, enc_file: LguEncryptedFile, cache_blocks: int = 4096):
        self.enc = enc_file
        self.cache_blocks = cache_blocks
        self._cache: OrderedDict[int, bytes] = OrderedDict()

        hdr = self.enc.read_at(0, PARTCLONE_HEADER_SIZE)
        if hdr[:15] != b"partclone-image":
            raise RuntimeError(f"Unexpected Partclone magic: {hdr[:15]!r}")
        self.fs_type = hdr[15:30].rstrip(b"\x00").decode("ascii", errors="replace")
        self.version = hdr[30:34].decode("ascii", errors="replace")
        if self.version != "0001":
            raise RuntimeError(f"Unsupported Partclone image version: {self.version!r} (expected '0001')")

        self.block_size = struct.unpack_from("<I", hdr, 36)[0]
        self.total_blocks = struct.unpack_from("<Q", hdr, 48)[0]
        self.used_blocks = struct.unpack_from("<Q", hdr, 56)[0]
        if self.block_size != 4096:
            raise RuntimeError(f"Unsupported block_size: {self.block_size} (expected 4096)")

        # Read 1-byte-per-block bitmap and build O(1) ext4_blk -> packed_idx map
        bm = self.enc.read_at(PARTCLONE_HEADER_SIZE, self.total_blocks)
        magic_off = PARTCLONE_HEADER_SIZE + self.total_blocks
        bm_magic = self.enc.read_at(magic_off, 8)
        if bm_magic != PARTCLONE_BITMAP_MAGIC:
            raise RuntimeError(f"Invalid Partclone bitmap magic: {bm_magic!r}")

        self.data_start = magic_off + 8
        self.stride = self.block_size + 4  # 4096 data + 4-byte CRC32 per block
        self._zero_block = b"\x00" * self.block_size

        # Validate expected encrypted payload size matches exactly
        expected_end = self.data_start + self.used_blocks * self.stride
        if self.enc.payload_size < expected_end:
            raise RuntimeError(
                f"Truncated Partclone payload: {self.enc.payload_size} < {expected_end}"
            )

        blk_map = array.array("i", [-1]) * self.total_blocks
        next_idx = 0
        for b_no, flag in enumerate(bm):
            if flag:
                blk_map[b_no] = next_idx
                next_idx += 1
        if next_idx != self.used_blocks:
            raise RuntimeError(f"Bitmap used count mismatch: {next_idx} != {self.used_blocks}")
        self._blk_map = blk_map

    def read_block(self, blk_no: int) -> bytes:
        if blk_no < 0 or blk_no >= self.total_blocks:
            return self._zero_block
        idx = self._blk_map[blk_no]
        if idx < 0:
            return self._zero_block
        cached = self._cache.get(blk_no)
        if cached is not None:
            self._cache.move_to_end(blk_no)
            return cached
        raw = self.enc.read_at(self.data_start + idx * self.stride, self.block_size)
        if len(raw) < self.block_size:
            raw += b"\x00" * (self.block_size - len(raw))
        self._cache[blk_no] = raw
        if len(self._cache) > self.cache_blocks:
            self._cache.popitem(last=False)
        return raw

    def read_contiguous_blocks(self, start_blk: int, count: int) -> bytes:
        """Fast batched decrypt when blocks are sequential in the packed Partclone stream."""
        if count <= 0:
            return b""
        if count == 1:
            return self.read_block(start_blk)

        out = bytearray()
        bs = self.block_size
        stride = self.stride
        i = 0
        while i < count:
            cur_blk = start_blk + i
            if cur_blk < 0 or cur_blk >= self.total_blocks:
                out.extend(self._zero_block)
                i += 1
                continue
            cur_idx = self._blk_map[cur_blk]
            if cur_idx < 0:
                out.extend(self._zero_block)
                i += 1
                continue
            # Check how many consecutive blocks are packed sequentially
            run = 1
            while i + run < count and cur_blk + run < self.total_blocks:
                if self._blk_map[cur_blk + run] == cur_idx + run:
                    run += 1
                else:
                    break
            if run == 1:
                out.extend(self.read_block(cur_blk))
            else:
                # Read up to 256 blocks (~1 MB) per AES batch for peak speed
                off = 0
                while off < run:
                    batch = min(256, run - off)
                    raw = self.enc.read_at(
                        self.data_start + (cur_idx + off) * stride,
                        batch * stride - 4,
                    )
                    for j in range(batch):
                        s = j * stride
                        out.extend(raw[s : s + bs])
                    off += batch
            i += run
        return bytes(out)


class Ext4Inode:
    __slots__ = ("ino", "mode", "size", "flags", "blocks_512", "i_block")

    def __init__(self, ino: int, mode: int, size: int, flags: int, blocks_512: int, i_block: bytes):
        self.ino = ino
        self.mode = mode
        self.size = size
        self.flags = flags
        self.blocks_512 = blocks_512
        self.i_block = i_block

    @property
    def is_dir(self) -> bool:
        return (self.mode & S_IFMT) == S_IFDIR

    @property
    def is_reg(self) -> bool:
        return (self.mode & S_IFMT) == S_IFREG

    @property
    def is_lnk(self) -> bool:
        return (self.mode & S_IFMT) == S_IFLNK

    @property
    def perm(self) -> int:
        return stat.S_IMODE(self.mode)


class Ext4Reader:
    """Read-only Ext4 parser over PartcloneV1Image."""

    def __init__(self, img: PartcloneV1Image):
        self.img = img
        blk0 = img.read_block(0)
        sb = blk0[1024:2048]
        magic = struct.unpack_from("<H", sb, 0x38)[0]
        if magic != EXT4_SUPER_MAGIC:
            raise RuntimeError(f"Invalid Ext4 superblock magic: 0x{magic:04x}")

        self.inodes_count = struct.unpack_from("<I", sb, 0x00)[0]
        self.blocks_count = struct.unpack_from("<I", sb, 0x04)[0]
        self.first_data_block = struct.unpack_from("<I", sb, 0x14)[0]
        self.log_block_size = struct.unpack_from("<I", sb, 0x18)[0]
        self.block_size = 1024 << self.log_block_size
        self.blocks_per_group = struct.unpack_from("<I", sb, 0x20)[0]
        self.inodes_per_group = struct.unpack_from("<I", sb, 0x28)[0]
        rev_level = struct.unpack_from("<I", sb, 0x4C)[0]
        self.inode_size = struct.unpack_from("<H", sb, 0x58)[0] if rev_level >= 1 else 128
        self.feature_incompat = struct.unpack_from("<I", sb, 0x60)[0]
        desc_size = struct.unpack_from("<H", sb, 0xFE)[0] if (self.feature_incompat & 0x80) else 32
        self.desc_size = max(32, desc_size)
        self.is_64bit = bool(self.feature_incompat & 0x80)

        self.groups_count = (self.blocks_count - self.first_data_block + self.blocks_per_group - 1) // self.blocks_per_group
        gdt_start_blk = self.first_data_block + 1
        gdt_bytes_needed = self.groups_count * self.desc_size
        gdt_blks = (gdt_bytes_needed + self.block_size - 1) // self.block_size
        self._gdt = self.img.read_contiguous_blocks(gdt_start_blk, gdt_blks)
        self._inode_cache: dict[int, Ext4Inode] = {}

    def _inode_table_block(self, group: int) -> int:
        off = group * self.desc_size
        lo = struct.unpack_from("<I", self._gdt, off + 8)[0]
        hi = struct.unpack_from("<I", self._gdt, off + 40)[0] if self.is_64bit and self.desc_size >= 64 else 0
        return lo | (hi << 32)

    def read_inode(self, ino: int) -> Ext4Inode:
        cached = self._inode_cache.get(ino)
        if cached is not None:
            return cached
        if ino <= 0 or ino > self.inodes_count:
            raise KeyError(f"Invalid inode number: {ino}")

        group = (ino - 1) // self.inodes_per_group
        idx = (ino - 1) % self.inodes_per_group
        byte_off = idx * self.inode_size
        blk = self._inode_table_block(group) + (byte_off // self.block_size)
        rel = byte_off % self.block_size
        raw = self.img.read_block(blk)[rel : rel + self.inode_size]

        mode = struct.unpack_from("<H", raw, 0x00)[0]
        size_lo = struct.unpack_from("<I", raw, 0x04)[0]
        blocks_512 = struct.unpack_from("<I", raw, 0x1C)[0]
        flags = struct.unpack_from("<I", raw, 0x20)[0]
        i_block = raw[0x28:0x64]
        size_high = struct.unpack_from("<I", raw, 0x6C)[0] if (mode & S_IFMT) == S_IFREG else 0
        size = size_lo | (size_high << 32)

        obj = Ext4Inode(ino, mode, size, flags, blocks_512, i_block)
        if len(self._inode_cache) < 32768:
            self._inode_cache[ino] = obj
        return obj

    def _collect_extents(self, node: bytes, out: list[tuple[int, int, int]]) -> None:
        magic, entries, _max_e, depth = struct.unpack_from("<HHHH", node, 0)
        if magic != EXT4_EXTENT_MAGIC:
            raise RuntimeError(f"Invalid ext4 extent magic: 0x{magic:04x}")
        if depth == 0:
            for i in range(entries):
                ee_block, ee_len, ee_start_hi, ee_start_lo = struct.unpack_from("<IHHI", node, 12 + i * 12)
                if ee_len > 0x8000:
                    # Uninitialized extent -> logical zeros (phys_blk = 0)
                    out.append((ee_block, ee_len - 0x8000, 0))
                else:
                    phys = ee_start_lo | (ee_start_hi << 32)
                    out.append((ee_block, ee_len, phys))
        else:
            for i in range(entries):
                _ei_block, ei_leaf_lo, ei_leaf_hi, _unused = struct.unpack_from("<IIHH", node, 12 + i * 12)
                child_blk = ei_leaf_lo | (ei_leaf_hi << 32)
                self._collect_extents(self.img.read_block(child_blk), out)

    def _collect_indirect_runs(self, inode: Ext4Inode, num_blocks: int) -> list[tuple[int, int, int]]:
        ptrs = struct.unpack_from("<15I", inode.i_block, 0)
        ppb = self.block_size // 4
        phys_list: list[int] = []

        def walk_ind(blk: int, depth: int) -> None:
            if len(phys_list) >= num_blocks:
                return
            if blk == 0:
                phys_list.extend([0] * min(ppb ** depth, num_blocks - len(phys_list)))
                return
            data = self.img.read_block(blk)
            sub_ptrs = struct.unpack_from(f"<{ppb}I", data, 0)
            if depth == 1:
                take = min(ppb, num_blocks - len(phys_list))
                phys_list.extend(sub_ptrs[:take])
            else:
                for p in sub_ptrs:
                    if len(phys_list) >= num_blocks:
                        break
                    walk_ind(p, depth - 1)

        phys_list.extend(ptrs[: min(12, num_blocks)])
        if len(phys_list) < num_blocks:
            walk_ind(ptrs[12], 1)
        if len(phys_list) < num_blocks:
            walk_ind(ptrs[13], 2)
        if len(phys_list) < num_blocks:
            walk_ind(ptrs[14], 3)

        # Merge contiguous physical runs
        runs: list[tuple[int, int, int]] = []
        i = 0
        while i < len(phys_list):
            p = phys_list[i]
            ln = 1
            while i + ln < len(phys_list):
                if p == 0 and phys_list[i + ln] == 0:
                    ln += 1
                elif p != 0 and phys_list[i + ln] == p + ln:
                    ln += 1
                else:
                    break
            runs.append((i, ln, p))
            i += ln
        return runs

    def read_file_bytes(self, inode: Ext4Inode) -> bytes:
        if inode.size == 0:
            return b""
        bs = self.block_size
        num_blocks = (inode.size + bs - 1) // bs

        if inode.flags & EXT4_EXTENTS_FL:
            runs: list[tuple[int, int, int]] = []
            self._collect_extents(inode.i_block, runs)
        else:
            runs = self._collect_indirect_runs(inode, num_blocks)

        out = bytearray()
        logical_pos = 0
        for l_start, l_len, phys_start in runs:
            if logical_pos >= num_blocks:
                break
            if l_start > logical_pos:
                gap = min(l_start, num_blocks) - logical_pos
                out.extend(b"\x00" * (gap * bs))
                logical_pos += gap
            if logical_pos >= num_blocks:
                break
            take = min(l_len, num_blocks - logical_pos)
            if phys_start == 0:
                out.extend(b"\x00" * (take * bs))
            else:
                out.extend(self.img.read_contiguous_blocks(phys_start, take))
            logical_pos += take

        if logical_pos < num_blocks:
            out.extend(b"\x00" * ((num_blocks - logical_pos) * bs))
        return bytes(out[: inode.size])

    def read_symlink(self, inode: Ext4Inode) -> str:
        if inode.size <= 60 and inode.blocks_512 == 0:
            return inode.i_block[: inode.size].decode("utf-8", errors="surrogateescape")
        return self.read_file_bytes(inode).decode("utf-8", errors="surrogateescape")

    def list_dir(self, inode: Ext4Inode) -> list[tuple[str, int, int]]:
        raw = self.read_file_bytes(inode)
        entries: list[tuple[str, int, int]] = []
        off = 0
        total = len(raw)
        while off + 8 <= total:
            child_ino, rec_len, name_len, file_type = struct.unpack_from("<IHBB", raw, off)
            if rec_len < 8 or off + rec_len > total:
                break
            if child_ino != 0 and name_len > 0:
                name = raw[off + 8 : off + 8 + name_len].decode("utf-8", errors="surrogateescape")
                if name not in (".", ".."):
                    entries.append((name, child_ino, file_type))
            off += rec_len
        return entries

    def resolve_path(self, path: str, follow_final: bool = False) -> Ext4Inode:
        parts = [p for p in path.split("/") if p]
        cur_ino = 2  # root inode
        hops = 0
        idx = 0
        while idx < len(parts):
            part = parts[idx]
            cur = self.read_inode(cur_ino)
            if not cur.is_dir:
                raise FileNotFoundError(f"Not a directory while resolving {path!r}: {part!r}")
            found = None
            for name, child_ino, _ftype in self.list_dir(cur):
                if name == part:
                    found = child_ino
                    break
            if found is None:
                raise FileNotFoundError(f"Path not found in Ext4 image: {path}")
            child = self.read_inode(found)
            is_last = idx == len(parts) - 1
            if child.is_lnk and (not is_last or follow_final):
                hops += 1
                if hops > 16:
                    raise RuntimeError(f"Too many symlink levels resolving {path}")
                target = self.read_symlink(child)
                if target.startswith("/"):
                    parts = [p for p in target.split("/") if p] + parts[idx + 1 :]
                    cur_ino = 2
                    idx = 0
                else:
                    parts = parts[:idx] + [p for p in target.split("/") if p] + parts[idx + 1 :]
                    cur_ino = 2
                    idx = 0
                continue
            cur_ino = found
            idx += 1
        return self.read_inode(cur_ino)

    def exists(self, path: str) -> bool:
        try:
            self.resolve_path(path, follow_final=False)
            return True
        except FileNotFoundError:
            return False

    def read_path_bytes(self, path: str) -> bytes:
        inode = self.resolve_path(path, follow_final=True)
        if not inode.is_reg:
            raise RuntimeError(f"Path is not a regular file: {path}")
        return self.read_file_bytes(inode)

    def walk_tree(
        self, root_path: str, archive_prefix: str
    ) -> Iterator[tuple[str, str, int, Ext4Inode | str]]:
        """
        Recursively yield (arc_posix_path, kind ('D'|'F'|'L'), mode, inode_or_linktarget)
        starting at root_path mapped to archive_prefix (e.g. '/app/lib' -> 'app/lib').
        """
        root_inode = self.resolve_path(root_path, follow_final=False)
        prefix = archive_prefix.strip("/")
        if root_inode.is_lnk:
            yield (prefix, "L", 0o777, self.read_symlink(root_inode))
            return
        if root_inode.is_reg:
            yield (prefix, "F", root_inode.perm, root_inode)
            return
        if not root_inode.is_dir:
            return

        yield (prefix, "D", root_inode.perm, root_inode)
        stack: list[tuple[str, Ext4Inode]] = [(prefix, root_inode)]
        while stack:
            cur_arc, cur_inode = stack.pop()
            for name, child_ino, _ftype in sorted(self.list_dir(cur_inode), key=lambda x: x[0]):
                child = self.read_inode(child_ino)
                child_arc = f"{cur_arc}/{name}"
                if child.is_dir:
                    yield (child_arc, "D", child.perm, child)
                    stack.append((child_arc, child))
                elif child.is_lnk:
                    yield (child_arc, "L", 0o777, self.read_symlink(child))
                elif child.is_reg:
                    yield (child_arc, "F", child.perm, child)
