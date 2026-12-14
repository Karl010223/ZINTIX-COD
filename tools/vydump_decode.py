#!/usr/bin/env python3
"""
VYDUMP Decoder: Dekomprimiert Vyper-Dumps (XPRESS-Huffman, MS-XCA).

Usage:
    python vydump_decode.py <input.vydump> [output.bin]

Format: VYDUMP01 Header + Sections mit XPRESS-Huffman komprimiert.
Jede Section: 4-Byte compressed_size + N Bloecke a 64KB (256-Byte Huffman-Tabelle + Bitstream).
"""
import struct
import sys
import os

def build_decode_table(length_data):
    """256 Bytes → 512 Symbol-Laengen → 15-Bit Lookup-Tabelle."""
    sym_len = []
    for b in length_data:
        sym_len.append(b & 0xF)
        sym_len.append((b >> 4) & 0xF)

    max_len = max((l for l in sym_len if l > 0), default=0)
    if max_len == 0 or max_len > 15:
        return None, None, 0

    bl_count = [0] * 16
    for l in sym_len:
        if l > 0:
            bl_count[l] += 1

    code = 0
    next_code = [0] * 16
    for bits in range(1, 16):
        code = (code + bl_count[bits - 1]) << 1
        next_code[bits] = code

    # 15-Bit Direct-Lookup
    decode_sym = [0] * 32768
    decode_len = [0] * 32768
    for sym in range(512):
        cl = sym_len[sym]
        if cl == 0:
            continue
        c = next_code[cl]
        next_code[cl] += 1
        c_shifted = c << (15 - cl)
        fill = 1 << (15 - cl)
        for j in range(fill):
            idx = c_shifted | j
            if idx < 32768:
                decode_sym[idx] = sym
                decode_len[idx] = cl

    return decode_sym, decode_len, max_len


def decompress_block(data, offset, max_output=65536):
    """Dekomprimiert einen XPRESS-Huffman Block (max 64KB Output)."""
    if offset + 260 > len(data):
        return None, offset

    decode_sym, decode_len, max_len = build_decode_table(data[offset:offset + 256])
    if decode_sym is None:
        return None, offset

    pos = offset + 256

    # 32-Bit MSB Buffer: 2x uint16 LE einlesen
    if pos + 4 > len(data):
        return None, offset
    w0 = data[pos] | (data[pos + 1] << 8); pos += 2
    w1 = data[pos] | (data[pos + 1] << 8); pos += 2
    buf = (w0 << 16) | w1
    nbits = 32

    output = bytearray()

    while len(output) < max_output:
        # Refill wenn noetig
        while nbits < 15 and pos + 1 < len(data):
            w = data[pos] | (data[pos + 1] << 8); pos += 2
            buf = ((buf << 16) | w) & 0xFFFFFFFF
            nbits += 16

        if nbits < 1:
            break

        # Top 15 Bits → Symbol
        idx = (buf >> (nbits - 15)) & 0x7FFF
        sym = decode_sym[idx]
        cl = decode_len[idx]
        if cl == 0:
            break
        nbits -= cl

        if sym < 256:
            output.append(sym)
        else:
            match_val = sym - 256
            len_code = match_val >> 4
            off_bits = match_val & 0xF

            # Match-Laenge
            ml = len_code
            if ml == 15:
                if pos >= len(data):
                    break
                extra = data[pos]; pos += 1
                if extra == 255:
                    if pos + 1 >= len(data):
                        break
                    ml = data[pos] | (data[pos + 1] << 8); pos += 2
                else:
                    ml = extra + 15
            ml += 3

            # Match-Offset
            if off_bits == 0:
                mo = 1
            else:
                while nbits < off_bits and pos + 1 < len(data):
                    w = data[pos] | (data[pos + 1] << 8); pos += 2
                    buf = ((buf << 16) | w) & 0xFFFFFFFF
                    nbits += 16
                if nbits < off_bits:
                    break
                extra = (buf >> (nbits - off_bits)) & ((1 << off_bits) - 1)
                nbits -= off_bits
                mo = (1 << off_bits) | extra

            if mo > len(output) or mo == 0:
                break
            for _ in range(ml):
                if len(output) >= max_output:
                    break
                output.append(output[-mo])

    return bytes(output), pos


def decode_vydump(input_path, output_path=None):
    """Dekomprimiert eine .vydump Datei."""
    print(f"Lade {input_path}...")
    with open(input_path, "rb") as f:
        data = f.read()

    # Header
    magic = data[:8]
    if magic != b"VYDUMP01":
        print(f"FEHLER: Kein VYDUMP01 (magic={magic})")
        return False

    version = struct.unpack_from("<I", data, 0x08)[0]
    image_base = struct.unpack_from("<I", data, 0x0C)[0]
    total_uncomp = struct.unpack_from("<I", data, 0x10)[0]
    num_sections = struct.unpack_from("<I", data, 0x18)[0]

    print(f"Version:     {version}")
    print(f"Image Base:  0x{image_base:08X}")
    print(f"Uncomp Size: 0x{total_uncomp:X} ({total_uncomp / 1048576:.1f} MB)")
    print(f"Sections:    {num_sections}")
    print()

    # Section 0: compressed_size bei 0x40, Daten bei 0x44
    output = bytearray()
    offset = 0x44
    sec0_comp = struct.unpack_from("<I", data, 0x40)[0]
    sec_boundaries = [(0x44, sec0_comp)]

    # Weitere Sections finden
    next_start = 0x44 + sec0_comp
    for s in range(1, num_sections):
        if next_start + 4 > len(data):
            break
        # Section-Header: evtl. 4+ Bytes Metadaten vor Huffman-Tabelle
        # Heuristik: teste ob offset oder offset+4 eine gueltige Huffman-Tabelle hat
        best_off = next_start
        best_score = 0
        for try_off in [next_start, next_start + 4, next_start + 8, next_start + 12, next_start + 16]:
            if try_off + 256 > len(data):
                continue
            score = sum(1 for i in range(256) for v in [data[try_off + i] & 0xF, (data[try_off + i] >> 4) & 0xF] if 5 <= v <= 11)
            if score > best_score:
                best_score = score
                best_off = try_off
        sec_boundaries.append((best_off, 0))  # comp_size unknown
        # Fuer die naechste Section muessen wir dekomprimieren um das Ende zu finden
        next_start = best_off  # wird nach Dekomprimierung aktualisiert

    # Dekomprimiere alle Sections
    total_blocks = 0
    for sec_num in range(len(sec_boundaries)):
        sec_start, sec_comp = sec_boundaries[sec_num]
        sec_end = sec_start + sec_comp if sec_comp > 0 else len(data)
        offset = sec_start
        sec_output_start = len(output)
        blocks = 0

        while offset < sec_end and len(output) < total_uncomp:
            remaining = min(65536, total_uncomp - len(output))
            chunk, offset = decompress_block(data, offset, remaining)
            if chunk is None or len(chunk) == 0:
                break
            output.extend(chunk)
            blocks += 1

        sec_size = len(output) - sec_output_start
        total_blocks += blocks
        print(f"Section {sec_num:2d}: {sec_size:>12,d} bytes  ({blocks:>5d} blocks)  offset 0x{sec_start:X}")

        # Update next section start
        if sec_num + 1 < len(sec_boundaries):
            sec_boundaries[sec_num + 1] = (offset, sec_boundaries[sec_num + 1][1])
        elif sec_num + 1 < num_sections:
            sec_boundaries.append((offset, 0))

    print()
    print(f"Total:       {len(output):>12,d} bytes  ({len(output) / 1048576:.1f} MB)")
    print(f"Blocks:      {total_blocks}")
    print(f"Coverage:    {len(output) / total_uncomp * 100:.1f}%")

    # Output speichern
    if output_path is None:
        output_path = os.path.splitext(input_path)[0] + ".bin"
    with open(output_path, "wb") as f:
        f.write(output)
    print(f"\nGespeichert: {output_path}")

    # Quick-Check
    if output[:2] == b"MZ":
        print("PE Header gefunden (MZ) ✓")
    else:
        print(f"Erste Bytes: {output[:16].hex()}")

    return True


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <input.vydump> [output.bin]")
        sys.exit(1)
    out = sys.argv[2] if len(sys.argv) > 2 else None
    if not decode_vydump(sys.argv[1], out):
        sys.exit(1)
