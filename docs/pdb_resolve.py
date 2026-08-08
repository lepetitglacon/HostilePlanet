#!/usr/bin/env python3
"""Résout des RVA de crash contre les publics (S_PUB32) d'un PDB, sans dépendance."""
import struct, sys, bisect
import pefile

PDB = "/home/esteban/Games/Heroic/Satisfactory/FactoryGame/Binaries/Win64/FactoryGameEGS-FactoryGame-Win64-Shipping.pdb"
DLL = "/home/esteban/Games/Heroic/Satisfactory/FactoryGame/Binaries/Win64/FactoryGameEGS-FactoryGame-Win64-Shipping.dll"
RVAS = [int(a, 16) for a in sys.argv[1:]]

data = open(PDB, "rb").read()
assert data[:24] == b"Microsoft C/C++ MSF 7.00", "pas un PDB MSF7"
block_size, _free, _nblocks, dir_bytes, _unk, block_map_addr = struct.unpack_from("<6I", data, 32)

def read_blocks(indices):
    return b"".join(data[i * block_size:(i + 1) * block_size] for i in indices)

# Blocs du répertoire de flux
n_dir_blocks = -(-dir_bytes // block_size)
dir_block_indices = struct.unpack_from(f"<{n_dir_blocks}I", data, block_map_addr * block_size)
directory = read_blocks(dir_block_indices)[:dir_bytes]

num_streams = struct.unpack_from("<I", directory, 0)[0]
sizes = struct.unpack_from(f"<{num_streams}I", directory, 4)
off = 4 + 4 * num_streams
stream_blocks = []
for s in sizes:
    n = 0 if s in (0, 0xFFFFFFFF) else -(-s // block_size)
    stream_blocks.append(struct.unpack_from(f"<{n}I", directory, off))
    off += 4 * n

def read_stream(idx):
    s = sizes[idx]
    if s in (0, 0xFFFFFFFF):
        return b""
    return read_blocks(stream_blocks[idx])[:s]

# DBI (flux 3) → index du flux de records de symboles
dbi = read_stream(3)
sym_record_stream = struct.unpack_from("<H", dbi, 20)[0]
print(f"flux de symboles : #{sym_record_stream}, {sizes[sym_record_stream]/1e6:.1f} Mo", file=sys.stderr)
syms = read_stream(sym_record_stream)

# Sections du DLL pour convertir section:offset → RVA (1-indexé côté PDB)
pe = pefile.PE(DLL, fast_load=True)
section_va = [sec.VirtualAddress for sec in pe.sections]

addrs, names = [], []
off = 0
n = len(syms)
S_PUB32 = 0x110E
while off + 4 <= n:
    reclen, kind = struct.unpack_from("<HH", syms, off)
    if reclen < 2:
        break
    if kind == S_PUB32:
        _flags, sym_off, section = struct.unpack_from("<IIH", syms, off + 4)
        if 1 <= section <= len(section_va):
            end = syms.index(b"\0", off + 14)
            addrs.append(section_va[section - 1] + sym_off)
            names.append(syms[off + 14:end].decode(errors="replace"))
    off += 2 + reclen

order = sorted(range(len(addrs)), key=lambda i: addrs[i])
addrs_sorted = [addrs[i] for i in order]
names_sorted = [names[i] for i in order]
print(f"{len(addrs_sorted)} publics", file=sys.stderr)

for rva in RVAS:
    i = bisect.bisect_right(addrs_sorted, rva) - 1
    print(f"--- RVA 0x{rva:x}")
    if i >= 0:
        print(f"    fonction : 0x{addrs_sorted[i]:x}  {names_sorted[i]}  (+0x{rva - addrs_sorted[i]:x})")
    if i + 1 < len(addrs_sorted):
        print(f"    suivante : 0x{addrs_sorted[i+1]:x}  {names_sorted[i+1]}")
