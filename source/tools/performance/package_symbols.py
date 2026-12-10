"""Package *matching* Zig PE/PDB identities for WPA/WinDbg attribution.

The Update contains the executables, and this separate CI artifact contains
their exact PDBs plus the original PE hashes and CodeView GUID/age. Never
symbolicate a trace from another binary merely because its version agrees.
"""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import struct
import uuid

def u32(b, at):
    return struct.unpack_from("<I", b, at)[0]

def sha256(path):
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()

def pe_identity(path):
    b = path.read_bytes()
    if b[:2] != b"MZ":
        raise ValueError(f"Not a PE: {path}")
    pe = u32(b, 0x3C)
    if b[pe:pe+4] != b"PE\0\0":
        raise ValueError(f"No PE signature: {path}")
    sections = struct.unpack_from("<H", b, pe+6)[0]
    optional_size = struct.unpack_from("<H", b, pe+20)[0]
    opt = pe + 24
    magic = struct.unpack_from("<H", b, opt)[0]
    if magic not in (0x10b, 0x20b):
        raise ValueError(f"Unsupported PE optional header: {path}")
    directory = opt + (96 if magic == 0x10b else 112)
    if u32(b,directory-4) <= 6:
        raise ValueError(f"No PE debug directory: {path}")
    rva, size = struct.unpack_from("<II", b, directory+6*8)
    start = opt + optional_size
    def offset(addr, length):
        for i in range(sections):
            at = start+i*40
            va, raw_size, raw = struct.unpack_from("<III", b, at+12)
            if va <= addr and addr-va+length <= raw_size and raw+addr-va+length <= len(b):
                return raw+addr-va
        raise ValueError(f"Unmapped PE debug RVA: {path}")
    if not size or size % 28:
        raise ValueError(f"Invalid PE debug directory: {path}")
    at = offset(rva,size)
    for entry in range(at,at+size,28):
        kind, n, address, pointer = struct.unpack_from("<IIII", b, entry+12)
        if kind != 2 or n < 24:
            continue
        if not pointer:
            pointer = offset(address,n)
        if pointer+n <= len(b) and b[pointer:pointer+4] == b"RSDS":
            return b[pointer+4:pointer+20], u32(b,pointer+20)
    raise ValueError(f"No RSDS record: {path}")

def pdb_identity(path):
    # MSF v7 superblock, block-map and stream directory. Seek to the PDB
    # info stream (stream 1) rather than loading a potentially huge PDB.
    with path.open("rb") as f:
        head = f.read(56)
        if head[:32] != b"Microsoft C/C++ MSF 7.00\r\n\x1aDS\0\0\0":
            raise ValueError(f"Not an MSF 7.0 PDB: {path}")
        block, blocks, n, map_block = u32(head,32),u32(head,40),u32(head,44),u32(head,52)
        if block<512 or block>65536 or block&(block-1) or blocks*block>path.stat().st_size or not 4<=n<=64*1024*1024 or map_block>=blocks:
            raise ValueError(f"Invalid PDB superblock: {path}")
        def block_read(index, size):
            if index>=blocks or size<0 or index*block+size>blocks*block:
                raise ValueError(f"PDB block out of range: {path}")
            f.seek(index*block); result=f.read(size)
            if len(result)!=size:
                raise ValueError(f"Truncated PDB: {path}")
            return result
        part_count=(n+block-1)//block
        parts=block_read(map_block,part_count*4)
        directory=b"".join(block_read(u32(parts,i*4),block) for i in range(part_count))[:n]
        streams=u32(directory,0)
        if not 2<=streams<=(n-4)//4:
            raise ValueError(f"Invalid PDB streams: {path}")
        sizes=struct.unpack_from(f"<{streams}I",directory,4)
        # Skip stream 0's block list. Stream 1 has the GUID and age.
        first_blocks=0 if sizes[0]==0xffffffff else (sizes[0]+block-1)//block
        stream1_offset=4+streams*4+first_blocks*4
        if sizes[1]<28 or sizes[1]==0xffffffff or stream1_offset+4>len(directory):
            raise ValueError(f"Missing PDB info stream: {path}")
        info=block_read(u32(directory,stream1_offset),28)
        return info[12:28],u32(info,8)

def matching(image,pdb):
    a=pe_identity(image);b=pdb_identity(pdb)
    if a!=b:
        raise ValueError(f"Mismatched PE and PDB: {image.name}, {pdb.name}")
    return {"guid":str(uuid.UUID(bytes_le=a[0])),"age":a[1],
            "image":image.name,"imageSha256":sha256(image),
            "pdb":pdb.name,"pdbSha256":sha256(pdb)}

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument("--root",type=Path,required=True)
    parser.add_argument("--out",type=Path,required=True)
    parser.add_argument("--commit",required=True)
    a=parser.parse_args()
    a.out.mkdir(parents=True,exist_ok=True)
    records=[]
    for name in ("RA2Toolbox.exe","GameRuntime.dll","GameRuntimeHost32.exe"):
        image=a.root/name;pdb=image.with_suffix(".pdb")
        if not image.is_file() or not pdb.is_file():
            raise SystemExit(f"Matching symbol artifact missing: {name}")
        records.append(matching(image,pdb))
        shutil.copy2(pdb,a.out/pdb.name)
    (a.out/"symbol-identity.json").write_text(json.dumps({"commit":a.commit,"images":records},indent=2)+"\n",encoding="utf-8")
    for name in ("RA2Performance.wprp","Record-RA2Performance.ps1","README.md"):
        shutil.copy2(Path(__file__).parent/name,a.out/name)
    print("PASS matched PE/PDB CodeView GUID and age for all three components")

if __name__ == "__main__":
    main()
