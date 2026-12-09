#!/usr/bin/env python3
"""Minimal .papp v2 packer for a small app with no FAST (internal SRAM) code.
Usage: pack.py app.elf app.papp
Format (64-byte header + image + relocation records) as the launcher's loader expects."""
import struct, sys, zlib
from elftools.elf.elffile import ELFFile
from elftools.elf.relocation import RelocationSection

R_ABS32, R_HI20, R_LO12_I, R_LO12_S = 1, 2, 3, 4
RV32, RV_HI20, RV_LO12_I, RV_LO12_S = 1, 26, 27, 28
ABS = {RV32: R_ABS32, RV_HI20: R_HI20, RV_LO12_I: R_LO12_I, RV_LO12_S: R_LO12_S}
PCREL = {16, 17, 18, 19, 23, 24, 25, 44, 45, 57}            # position independent inside one region
SKIP = {0, 43, 51, 60, 61} | set(range(33, 43)) | set(range(52, 56))
FAST = 0x10000000

elf_path, out = sys.argv[1], sys.argv[2]
with open(elf_path, "rb") as f:
    elf = ELFFile(f)
    syms = {s.name: s["st_value"] for s in elf.get_section_by_name(".symtab").iter_symbols() if s.name}
    image_end, bss_end = syms["__papp_image_end"], syms["__bss_end"]
    image = bytearray(image_end)
    for sec in elf.iter_sections():
        if not (sec["sh_flags"] & 2) or not sec["sh_size"]:
            continue
        assert sec["sh_addr"] < FAST, f"FAST section {sec.name} not supported by this packer"
        if sec["sh_type"] != "SHT_NOBITS":
            image[sec["sh_addr"]:sec["sh_addr"] + sec["sh_size"]] = sec.data()
    relocs = []
    abs_hi = {}          # auipc offset -> absolute target (weak/undefined symbol): rewritten to lui
    lo_sites = []        # (offset, type, address of the paired auipc)
    for rs in elf.iter_sections():
        if not isinstance(rs, RelocationSection) or rs["sh_type"] != "SHT_RELA":
            continue
        if not (elf.get_section(rs["sh_info"])["sh_flags"] & 2):
            continue
        st = elf.get_section(rs["sh_link"])
        for r in rs.iter_relocations():
            t = r["r_info_type"]
            if t in SKIP or t in PCREL:
                s = st.get_symbol(r["r_info_sym"])
                if t == 23 and s["st_shndx"] in ("SHN_ABS", "SHN_UNDEF"):
                    abs_hi[r["r_offset"]] = (s["st_value"] + r["r_addend"]) & 0xFFFFFFFF
                elif t in (24, 25):
                    lo_sites.append((r["r_offset"], t, s["st_value"]))
                continue
            assert t in ABS, f"unsupported relocation type {t} at {r['r_offset']:#x}"
            s = st.get_symbol(r["r_info_sym"])
            if s["st_shndx"] in ("SHN_ABS", "SHN_UNDEF"):
                continue
            val = (s["st_value"] + r["r_addend"]) & 0xFFFFFFFF
            off = r["r_offset"]
            assert off + 4 <= image_end and val <= bss_end, f"reloc {off:#x} -> {val:#x} out of image"
            if t == RV32:
                assert struct.unpack_from("<I", image, off)[0] == val
            relocs.append((off, ABS[t], val))
for hi_off, val in sorted(abs_hi.items()):
    insn = struct.unpack_from("<I", image, hi_off)[0]
    if insn & 0x7F == 0x37:
        continue
    assert insn & 0x7F == 0x17, f"expected auipc at {hi_off:#x}"
    struct.pack_into("<I", image, hi_off, ((((val + 0x800) >> 12) & 0xFFFFF) << 12) | (insn & 0xF80) | 0x37)
    for o, t, lab in lo_sites:
        if lab != hi_off:
            continue
        lo = val & 0xFFF
        i2 = struct.unpack_from("<I", image, o)[0]
        i2 = (i2 & 0x01FFF07F) | ((lo >> 5) << 25) | ((lo & 0x1F) << 7) if t == 25 else (i2 & 0x000FFFFF) | (lo << 20)
        struct.pack_into("<I", image, o, i2)
    print(f"auipc at {hi_off:#x} -> lui {val:#x}")
relocs.sort()
imp_s, imp_e = syms["__papp_imports_start"], syms["__papp_imports_end"]
assert (imp_e - imp_s) % 12 == 0
rel = b"".join(struct.pack("<II", o | (t << 28), v) for o, t, v in relocs)
hdr = struct.pack("<IHHIIIIIIIIIIII8x", 0x32504150, 1, 64, 0, len(image), bss_end - image_end,
                  syms["_papp_start"], imp_s, (imp_e - imp_s) // 12, syms.get("__papp_manifest", 0),
                  len(relocs), zlib.crc32(bytes(image)) & 0xFFFFFFFF, zlib.crc32(rel) & 0xFFFFFFFF, 0, 0)
assert len(hdr) == 64
open(out, "wb").write(hdr + bytes(image) + rel)
print(f"{out}: image {len(image)} B, bss {bss_end - image_end} B, {len(relocs)} relocs, "
      f"{(imp_e - imp_s) // 12} imports")
