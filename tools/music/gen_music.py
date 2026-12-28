#!/usr/bin/env python3
"""Relocate the BAL8TRO (bal8tro.prg, music by Jammer) engine/data for Zoliky/64.

The source block is the exact memory image $B000-$BF50 extracted from
bal8tro.prg (tools/music/bal8tro_music.bin), containing the 25-register SID
snapshot player at $B000-$B45D, its tables and the full song/pattern data.

The player is placed unchanged (absolute operands and internal pointer tables
are relocated) into free RAM regions of Zoliky/64:
  runtime  $0400-$07FF  boot-copied state + tables/sequences/order/patterns
  runtime  $BA00-$BFFF  player code + constants + note frequencies + patterns
  runtime  $C622-$CBFF  patterns + small reset tables
The $0400 image is stored in the PRG at $CC00-$CFFF (colour-matrix RAM, which
gfx_init clears after the boot copy) and copied to $0400 at startup.

Outputs src/c64/music_blob.c and src/c64/music_blob.h.
"""
from pathlib import Path
import sys

ROOT = Path(__file__).resolve().parents[2]
BIN = ROOT / "tools/music/bal8tro_music.bin"
OUT_C = ROOT / "src/c64/music_blob.c"
OUT_H = ROOT / "src/c64/music_blob.h"

ORIG_BASE = 0xB000
BLOCK_LEN = 0xF51
STATE_ORIG = 0xB473
STATE_END = 0xB4E0
STATE_LEN = STATE_END - STATE_ORIG          # 109
STATE_RT = 0x0400

CODE_ORIG = 0xB000
CODE_END = 0xB45E
CODE_RT = 0xBA00
CONST_ORIG = 0xB45E
CONST_END = 0xB473
CONST_RT = CODE_RT + (CODE_END - CODE_ORIG)
FREQ_ORIG = 0xB4E0
FREQ_END = 0xB5A0
FREQ_RT = CONST_RT + (CONST_END - CONST_ORIG)

TABLES_ORIG = 0xB5A0   # 3 song ptrs, 46 pattern ptrs, 9 x 21 preset tables
TABLES_END = 0xB6BE
SEQS_ORIG = 0xB6BE
SEQS_END = 0xB847
ORDER_ORIG = 0xB847
ORDER_END = 0xB8B9
PATTERNS_ORIG = 0xB8B9
PATTERNS_END = 0xBF51

R0_BASE, R0_SIZE = 0x0400, 1024
R1_BASE, R1_SIZE = 0xBA00, 1536
R2_BASE, R2_SIZE = 0xC622, 1502
BOOT_LOAD = 0xCC00

# pattern lengths from the original order/pattern parser (each ends with 00)
PAT_LENS = [21,22,22,34,40,42,21,22,42,21,48,31,24,11,20,46,35,42,48,34,
            46,39,45,44,43,48,43,39,46,35,39,36,22,22,22,29,41,36,42,58,
            48,58,48,42,42,49]

# opcode table for patching absolute operands in the relocated 6502 code
ABS_MODES = {'abs': 3, 'abx': 3, 'aby': 3, 'ind': 3}
# Minimal 6502 opcode mode table (only need length/mode for instructions used)
def build_opcodes():
    T = {}
    def add(op, name, mode):
        ln = {'imp':1,'acc':1,'imm':2,'zp':2,'zpx':2,'zpy':2,'izx':2,'izy':2,
              'rel':2,'abs':3,'abx':3,'aby':3,'ind':3}[mode]
        T[op] = (name, mode, ln)
    tbl = """
00 BRK imp;01 ORA izx;05 ORA zp;06 ASL zp;08 PHP imp;09 ORA imm;0A ASL acc;0D ORA abs;0E ASL abs
10 BPL rel;11 ORA izy;15 ORA zpx;16 ASL zpx;18 CLC imp;19 ORA aby;1D ORA abx;1E ASL abx
20 JSR abs;21 AND izx;24 BIT zp;25 AND zp;26 ROL zp;28 PLP imp;29 AND imm;2A ROL acc;2C BIT abs;2D AND abs;2E ROL abs
30 BMI rel;31 AND izy;35 AND zpx;36 ROL zpx;38 SEC imp;39 AND aby;3D AND abx;3E ROL abx
40 RTI imp;41 EOR izx;45 EOR zp;46 LSR zp;48 PHA imp;49 EOR imm;4A LSR acc;4C JMP abs;4D EOR abs;4E LSR abs
50 BVC rel;51 EOR izy;55 EOR zpx;56 LSR zpx;58 CLI imp;59 EOR aby;5D EOR abx;5E LSR abx
60 RTS imp;61 ADC izx;65 ADC zp;66 ROR zp;68 PLA imp;69 ADC imm;6A ROR acc;6C JMP ind;6D ADC abs;6E ROR abs
70 BVS rel;71 ADC izy;75 ADC zpx;76 ROR zpx;78 SEI imp;79 ADC aby;7D ADC abx;7E ROR abx
81 STA izx;84 STY zp;85 STA zp;86 STX zp;88 DEY imp;8A TXA imp;8C STY abs;8D STA abs;8E STX abs
90 BCC rel;91 STA izy;94 STY zpx;95 STA zpx;96 STX zpy;98 TYA imp;99 STA aby;9A TXS imp;9D STA abx
A0 LDY imm;A1 LDA izx;A2 LDX imm;A4 LDY zp;A5 LDA zp;A6 LDX zp;A8 TAY imp;A9 LDA imm;AA TAX imp;AC LDY abs;AD LDA abs;AE LDX abs
B0 BCS rel;B1 LDA izy;B4 LDY zpx;B5 LDA zpx;B6 LDX zpy;B8 CLV imp;B9 LDA aby;BA TSX imp;BC LDY abx;BD LDA abx;BE LDX aby
C0 CPY imm;C1 CMP izx;C4 CPY zp;C5 CMP zp;C6 DEC zp;C8 INY imp;C9 CMP imm;CA DEX imp;CC CPY abs;CD CMP abs;CE DEC abs
D0 BNE rel;D1 CMP izy;D5 CMP zpx;D6 DEC zpx;D8 CLD imp;D9 CMP aby;DD CMP abx;DE DEC abx
E0 CPX imm;E1 SBC izx;E4 CPX zp;E5 SBC zp;E6 INC zp;E8 INX imp;E9 SBC imm;EA NOP imp;EC CPX abs;ED SBC abs;EE INC abs
F0 BEQ rel;F1 SBC izy;F5 SBC zpx;F6 INC zpx;F8 SED imp;F9 SBC aby;FD SBC abx;FE INC abx
"""
    for line in tbl.strip().splitlines():
        for item in line.split(';'):
            parts = item.split()
            add(int(parts[0], 16), parts[1], parts[2])
    return T

OPC = build_opcodes()

def main():
    raw = BIN.read_bytes()
    assert len(raw) == BLOCK_LEN, len(raw)
    def orig_slice(a, b):
        return raw[a - ORIG_BASE:b - ORIG_BASE]

    # pattern start addresses in original memory
    pat_ptrs = []
    pos = PATTERNS_ORIG
    for n in PAT_LENS:
        pat_ptrs.append(pos)
        pos += n
    assert pos == PATTERNS_END, hex(pos)
    assert len(PAT_LENS) == 46 and sum(PAT_LENS) == 1688
    # verify pattern pointer tables in original binary match
    for i, p in enumerate(pat_ptrs):
        lo = raw[(0xB5A6 + i) - ORIG_BASE]
        hi = raw[(0xB5D4 + i) - ORIG_BASE]
        assert (lo | (hi << 8)) == p, (i, hex(lo | (hi << 8)), hex(p))

    # layout
    r0 = bytearray(R0_SIZE)
    r1 = bytearray(R1_SIZE)
    r2 = bytearray(R2_SIZE)
    mapping = {}

    def put(buf, base, runtime, data, orig_start):
        off = runtime - base
        assert off >= 0 and off + len(data) <= len(buf), (hex(runtime), len(data), len(buf))
        buf[off:off + len(data)] = data
        for k in range(len(data)):
            mapping[orig_start + k] = runtime + k
        return runtime + len(data)

    # R0: state + tables + seqs + order + patterns 0,1,2,3,9
    put(r0, R0_BASE, R0_BASE, orig_slice(STATE_ORIG, STATE_END), STATE_ORIG)
    c0 = R0_BASE + STATE_LEN
    c0 = put(r0, R0_BASE, c0, orig_slice(TABLES_ORIG, TABLES_END), TABLES_ORIG)
    c0 = put(r0, R0_BASE, c0, orig_slice(SEQS_ORIG, SEQS_END), SEQS_ORIG)
    c0 = put(r0, R0_BASE, c0, orig_slice(ORDER_ORIG, ORDER_END), ORDER_ORIG)

    # R1: code + const + frequency table
    c1 = put(r1, R1_BASE, R1_BASE, orig_slice(CODE_ORIG, CODE_END), CODE_ORIG)
    c1 = put(r1, R1_BASE, c1, orig_slice(CONST_ORIG, CONST_END), CONST_ORIG)
    c1 = put(r1, R1_BASE, c1, orig_slice(FREQ_ORIG, FREQ_END), FREQ_ORIG)

    # R2 starts empty; assign patterns
    r0_pats = [0, 1, 2, 3, 9]
    r1_pats = [4, 5, 6, 7, 8, 11]
    r2_pats = [10] + [i for i in range(12, 46)]
    assert sorted(r0_pats + r1_pats + r2_pats) == list(range(46))
    new_pat = {}
    for i in r0_pats:
        a = c0
        c0 = put(r0, R0_BASE, a, orig_slice(pat_ptrs[i], pat_ptrs[i] + PAT_LENS[i]), pat_ptrs[i])
        new_pat[i] = a
    for i in r1_pats:
        a = c1
        c1 = put(r1, R1_BASE, a, orig_slice(pat_ptrs[i], pat_ptrs[i] + PAT_LENS[i]), pat_ptrs[i])
        new_pat[i] = a
    c2 = R2_BASE
    for i in r2_pats:
        a = c2
        c2 = put(r2, R2_BASE, a, orig_slice(pat_ptrs[i], pat_ptrs[i] + PAT_LENS[i]), pat_ptrs[i])
        new_pat[i] = a

    # reset tables in R2: nonzero initial state bytes and self-modified code bytes
    state = orig_slice(STATE_ORIG, STATE_END)
    state_pairs = []
    for i, v in enumerate(state):
        if v:
            state_pairs.append((i, v))
    assert len(state_pairs) == 8, state_pairs
    code_reset = [
        (0x07A, 0x00), (0x10C, 0x00), (0x140, 0x00), (0x144, 0x00),
        (0x189, 0x00), (0x18E, 0x00), (0x193, 0x00), (0x195, 0x0F),
        (0x264, 0x0C), (0x270, 0x0C), (0x2C6, 0x4D), (0x459, 0x0C),
    ]
    # verify reset values against the pristine image (except 0x0F etc)
    for off, val in code_reset:
        assert raw[off] == val, (hex(off), hex(raw[off]), hex(val))
    state_pair_off = c2 - R2_BASE
    for off, val in state_pairs:
        r2[c2 - R2_BASE] = off
        r2[c2 - R2_BASE + 1] = val
        c2 += 2
    code_reset_off = c2 - R2_BASE
    for off, val in code_reset:
        r2[c2 - R2_BASE] = off & 0xFF
        r2[c2 - R2_BASE + 1] = off >> 8
        r2[c2 - R2_BASE + 2] = val
        c2 += 3
    assert c0 <= R0_BASE + R0_SIZE and c1 <= R1_BASE + R1_SIZE and c2 <= R2_BASE + R2_SIZE

    # patch absolute operands in relocated code
    code = bytes(raw[CODE_ORIG - ORIG_BASE:CODE_END - ORIG_BASE])
    patched = bytearray(code)
    a = CODE_ORIG
    end = CODE_END
    unmapped = []
    while a < end:
        op = raw[a - ORIG_BASE]
        if op not in OPC:
            raise RuntimeError(f"bad opcode {op:02X} at {a:04X}")
        name, mode, ln = OPC[op]
        if a + ln > end:
            raise RuntimeError(f"instruction crosses code end at {a:04X}")
        if ln == 3 and mode in ABS_MODES:
            tgt = raw[a - ORIG_BASE + 1] | (raw[a - ORIG_BASE + 2] << 8)
            if tgt in mapping:
                nt = mapping[tgt]
                off = a - CODE_ORIG
                patched[off + 1] = nt & 0xFF
                patched[off + 2] = nt >> 8
            elif 0xB000 <= tgt < 0xC000:
                unmapped.append((a, name, tgt))
        a += ln
    assert not unmapped, unmapped[:10]
    r1[0:len(patched)] = patched

    # patch internal pointer tables (placed in R0: TABLES chunk)
    tables_rt = mapping[TABLES_ORIG]
    def ptable_set(orig_addr, value):
        off = tables_rt + (orig_addr - TABLES_ORIG) - R0_BASE
        assert 0 <= off < len(r0)
        r0[off] = value & 0xFF
    streams = [0xB847, 0xB86D, 0xB893]
    for i, s in enumerate(streams):
        nt = mapping[s]
        ptable_set(0xB5A0 + i, nt & 0xFF)
        ptable_set(0xB5A3 + i, nt >> 8)
    for i, p in enumerate(pat_ptrs):
        nt = new_pat[i]
        ptable_set(0xB5A6 + i, nt & 0xFF)
        ptable_set(0xB5D4 + i, nt >> 8)

    # verify no placeholders in pattern high byte overlap: B601 is both high byte
    # of pattern 45 pointer and unused preset-table slot 0; keep pointer correct.
    # header
    hdr = f"""/*
 * music_blob.h - relocated BAL8TRO music engine + song data (generated)
 *
 * Generated by tools/music/gen_music.py from tools/music/bal8tro_music.bin
 * (the exact $B000-$BF50 music image of bal8tro.prg). Do not edit by hand.
 */
#ifndef ZOLIKY_MUSIC_BLOB_H
#define ZOLIKY_MUSIC_BLOB_H

#include <stdint.h>

#define MUS_STATE_ADDR       0x{STATE_RT:04X}u
#define MUS_STATE_LEN        {STATE_LEN}u
#define MUS_CODE_ADDR        0x{CODE_RT:04X}u
#define MUS_TICK_ADDR        0x{CODE_RT + 0xFC:04X}u
#define MUS_BOOT_LOAD_ADDR   0x{BOOT_LOAD:04X}u
#define MUS_BOOT_SIZE        {R0_SIZE}u
#define MUS_R1_SIZE          {R1_SIZE}u
#define MUS_R2_SIZE          {R2_SIZE}u
#define MUS_STATE_PAIR_OFF   {state_pair_off}u
#define MUS_STATE_PAIR_COUNT {len(state_pairs)}u
#define MUS_CODE_RESET_OFF   {code_reset_off}u
#define MUS_CODE_RESET_COUNT {len(code_reset)}u

extern const uint8_t mus_boot[MUS_BOOT_SIZE];
extern const uint8_t mus_r1[MUS_R1_SIZE];
extern const uint8_t mus_r2[MUS_R2_SIZE];

#endif
"""
    OUT_H.write_text(hdr)

    def fmt_lines(data, per=16):
        out = []
        for i in range(0, len(data), per):
            chunk = data[i:i + per]
            out.append("    " + ", ".join(f"0x{b:02X}" for b in chunk) + ",")
        return "\n".join(out)

    csrc = f"""/*
 * music_blob.c - relocated BAL8TRO music engine + song data (generated)
 *
 * Generated by tools/music/gen_music.py from bal8tro.prg ($B000-$BF50).
 * Layout:
 *   mus_boot  load $CC00 (temporary copy source; copied to $0400 at boot)
 *   mus_r1    runtime $BA00-$BFFF (player code, constants, freq table, patterns)
 *   mus_r2    runtime $C622-$CBFF (patterns + reset tables)
 */
#include <stdint.h>
#include "music_blob.h"

#pragma section( mus_boot, 0 )
#pragma data( mus_boot )
__export const uint8_t mus_boot[MUS_BOOT_SIZE] = {{
{fmt_lines(r0)}
}};

#pragma section( mus_r1, 0 )
#pragma data( mus_r1 )
__export const uint8_t mus_r1[MUS_R1_SIZE] = {{
{fmt_lines(r1)}
}};

#pragma section( mus_r2, 0 )
#pragma data( mus_r2 )
__export const uint8_t mus_r2[MUS_R2_SIZE] = {{
{fmt_lines(r2)}
}};

#pragma data( data )
"""
    OUT_C.write_text(csrc)
    print(f"R0 used {c0 - R0_BASE}/{R0_SIZE} R1 used {c1 - R1_BASE}/{R1_SIZE} R2 used {c2 - R2_BASE}/{R2_SIZE}")
    print(f"state pairs {len(state_pairs)} at R2+{state_pair_off}; code reset {len(code_reset)} at R2+{code_reset_off}")
    print(f"mapping state=0400 code={CODE_RT:04X} const={CONST_RT:04X} freq={FREQ_RT:04X} tables={tables_rt:04X}")
    print("patterns:", " ".join(f"{i}:{new_pat[i]:04X}" for i in range(46)))

if __name__ == "__main__":
    main()
