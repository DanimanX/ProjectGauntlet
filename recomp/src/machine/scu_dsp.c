/* FireHearth recomp: the SCU DSP.
 *
 * Ports (0x25FE0080..8C): PPAF control/status (EX bit 16 starts the program, LE bit 15 loads
 * the PC from bits 7..0; reads give V E S Z C T0 in bits 23..18, EX, PC), PPD program RAM
 * (writes at the PC, which advances), PDA data RAM address (bank in bits 7..6), PDD data RAM
 * data. A started program runs to END/ENDI at once; its DMA transfers complete immediately.
 *
 * Instruction word, by the top bits:
 *   00 operation: ALU [29:26], X bus [25:20], Y bus [19:14], D1 bus [13:0]
 *   10 MVI imm,[d]: d [29:26], conditional when bit 25 (condition [24:19], 19-bit imm) else
 *      25-bit imm
 *   1100 DMA: hold [14], count from register when [13], RAM->D0 when [12], bank [10:8],
 *      D0 add mode [17:15], count imm [7:0] or register [2:0]
 *   1101 JMP: condition [25:19], target [7:0]     1110 BTM (bit 27 = 0) / LPS (bit 27 = 1)
 *   1111 END (bit 27 = 0) / ENDI (bit 27 = 1)
 * Conditions: bit 5 = jump when the flags are set (else when clear), bits 3..0 = T0 C S Z. */
#include "saturn.h"
#include <string.h>

#define D (s->scu.dsp)

static int64_t sx48(int64_t v) { return (int64_t)((uint64_t)v << 16) >> 16; }

static int cond(saturn_t *s, int c)
{
    if (!(c & 0xF)) return 1;
    int f = ((c & 1) && D.z_f) || ((c & 2) && D.s_f) || ((c & 4) && D.c_f);  /* T0 (DMA busy) is never set */
    return (c & 0x20) ? f : !f;
}

/* data RAM read for X/Y/D1 sources 0-3 = M0..M3, 4-7 = MC0..MC3 (post-increment) */
static uint32_t mread(saturn_t *s, int src, uint8_t inc[4])
{
    int b = src & 3;
    uint32_t v = D.data[b][D.ct[b] & 63];
    if (src & 4) inc[b] = 1;
    return v;
}

static void dwrite(saturn_t *s, int d, uint32_t v, uint8_t inc[4], uint8_t ct_set[4])
{
    switch (d) {
    case 0: case 1: case 2: case 3: D.data[d][D.ct[d] & 63] = v; inc[d] = 1; break;
    case 4: D.rx = v; break;
    case 5: D.p = (int32_t)v; break;                 /* PL, sign-extended into P */
    case 6: D.ra0 = v & 0x01FFFFFF; break;
    case 7: D.wa0 = v & 0x01FFFFFF; break;
    case 10: D.lop = (uint16_t)(v & 0xFFF); break;
    case 11: D.top = (uint8_t)v; break;
    case 12: case 13: case 14: case 15: D.ct[d - 12] = (uint8_t)(v & 63); ct_set[d - 12] = 1; break;
    default: break;
    }
}

static void do_dma(saturn_t *s, uint32_t op, uint8_t inc[4])
{
    static const uint32_t addv[8] = {0, 1, 2, 4, 8, 16, 32, 64};
    int to_d0 = (op >> 12) & 1, hold = (op >> 14) & 1, bank = (op >> 8) & 7;
    uint32_t n;
    if ((op >> 13) & 1) n = mread(s, op & 7, inc);
    else n = op & 0xFF;
    uint32_t add = addv[(op >> 15) & 7];
    if (to_d0) {                                     /* data RAM -> D0 at WA0 */
        uint32_t a = D.wa0 << 2;
        int b = bank & 3;
        int bbus = ((a & 0x0FFFFFFF) >= 0x05A00000u && (a & 0x0FFFFFFF) < 0x05FE0000u);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = D.data[b][D.ct[b] & 63];
            D.ct[b] = (uint8_t)((D.ct[b] + 1) & 63);
            if (bbus) { sat_wr16(s, a, (uint16_t)(v >> 16)); sat_wr16(s, a + 2, (uint16_t)v); a += add ? (add < 4 ? 4 : add) : 0; }
            else { sat_wr32(s, a, v); a += add ? (add < 4 ? 4 : add) : 0; }
        }
        if (!hold) D.wa0 = a >> 2;
    } else {                                         /* D0 at RA0 -> data RAM or program RAM */
        uint32_t a = D.ra0 << 2;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t v = sat_rd32(s, a);
            a += 4;
            if (bank >= 4) D.prog[(i) & 255] = v;
            else { D.data[bank][D.ct[bank] & 63] = v; D.ct[bank] = (uint8_t)((D.ct[bank] + 1) & 63); }
        }
        if (!hold) D.ra0 = a >> 2;
    }
}

static int exec_op(saturn_t *s, uint32_t op)
{
    uint8_t inc[4] = {0, 0, 0, 0};
    uint8_t ct_set[4] = {0, 0, 0, 0};
    int jump = -1;
    switch (op >> 30) {
    case 0: {
        /* ALU on the accumulator (values as at the start of the step) */
        int64_t alu = D.a;
        uint32_t acl = (uint32_t)D.a, pl = (uint32_t)D.p, r = acl;
        int alu_op = (op >> 26) & 0xF, set = 1;
        switch (alu_op) {
        case 1: r = acl & pl; D.c_f = 0; break;
        case 2: r = acl | pl; D.c_f = 0; break;
        case 3: r = acl ^ pl; D.c_f = 0; break;
        case 4: { uint64_t t = (uint64_t)acl + pl; r = (uint32_t)t; D.c_f = (int)(t >> 32); break; }
        case 5: { uint64_t t = (uint64_t)acl - pl; r = (uint32_t)t; D.c_f = (int)((t >> 32) & 1); break; }
        case 6: { int64_t t = sx48(D.a) + sx48(D.p); D.c_f = (int)((((uint64_t)t) >> 48) & 1); alu = sx48(t);
                  D.z_f = alu == 0; D.s_f = alu < 0; set = 0; break; }
        case 8: D.c_f = acl & 1; r = (uint32_t)((int32_t)acl >> 1); break;
        case 9: D.c_f = acl & 1; r = acl >> 1 | acl << 31; break;
        case 10: D.c_f = acl >> 31; r = acl << 1; break;
        case 11: D.c_f = acl >> 31; r = acl << 1 | acl >> 31; break;
        case 15: D.c_f = (acl >> 24) & 1; r = acl << 8 | acl >> 24; break;
        default: set = 0; break;
        }
        if (set) { alu = (D.a & ~(int64_t)0xFFFFFFFF) | r; D.z_f = r == 0; D.s_f = (int32_t)r < 0; }

        int64_t prod = sx48((int64_t)(int32_t)D.rx * (int32_t)D.ry);
        /* X bus: bit 25 MOV [s],X; bits 24..23: 2 MOV MUL,P, 3 MOV [s],P */
        int xs = (op >> 20) & 7, ys = (op >> 14) & 7;
        if ((op >> 25) & 1) D.rx = mread(s, xs, inc);
        switch ((op >> 23) & 3) {
        case 2: D.p = prod; break;
        case 3: D.p = (int32_t)mread(s, xs, inc); break;
        default: break;
        }
        /* Y bus: bit 19 MOV [s],Y; bits 18..17: 1 CLR A, 2 MOV ALU,A, 3 MOV [s],A */
        if ((op >> 19) & 1) D.ry = mread(s, ys, inc);
        switch ((op >> 17) & 3) {
        case 1: D.a = 0; break;
        case 2: D.a = alu; break;
        case 3: D.a = (int32_t)mread(s, ys, inc); break;
        default: break;
        }
        /* D1 bus */
        switch ((op >> 12) & 3) {
        case 1: dwrite(s, (op >> 8) & 0xF, (uint32_t)(int32_t)(int8_t)(op & 0xFF), inc, ct_set); break;
        case 3: {
            int src = op & 0xF;
            uint32_t v = src < 8 ? mread(s, src, inc) : src == 9 ? (uint32_t)alu : src == 10 ? (uint32_t)(alu >> 16) : 0;
            dwrite(s, (op >> 8) & 0xF, v, inc, ct_set);
            break;
        }
        default: break;
        }
        break;
    }
    case 2: {                                        /* MVI */
        int d = (op >> 26) & 0xF;
        uint32_t imm;
        if ((op >> 25) & 1) { if (!cond(s, (op >> 19) & 0x3F)) break; imm = (uint32_t)((int32_t)(op << 13) >> 13); }
        else imm = (uint32_t)((int32_t)(op << 7) >> 7);
        if (d == 12) { D.top = (uint8_t)(D.pc + 1); jump = (int)(imm & 0xFF); }   /* MVI imm,PC: a call */
        else dwrite(s, d, imm, inc, ct_set);
        break;
    }
    default:
        switch ((op >> 28) & 3) {
        case 0: do_dma(s, op, inc); break;
        case 1: if (((op >> 19) & 0x7F) == 0 || cond(s, (op >> 19) & 0x3F)) jump = (int)(op & 0xFF); break;
        case 2:
            if ((op >> 27) & 1) {                    /* LPS: repeat the next instruction LOP times */
                uint32_t next = D.prog[(D.pc + 1) & 255];
                while (D.lop) { D.lop--; exec_op(s, next); }
                jump = (D.pc + 2) & 255;
            } else if (D.lop) { D.lop--; jump = D.top; }   /* BTM */
            break;
        default:
            D.ex = 0;
            D.end_flag = 1;
            if ((op >> 27) & 1) scu_raise(s, SCU_DSP);
            break;
        }
        break;
    }
    for (int b = 0; b < 4; b++) if (inc[b] && !ct_set[b]) D.ct[b] = (uint8_t)((D.ct[b] + 1) & 63);
    return jump;
}

static void run(saturn_t *s)
{
    int delay_target = -1;
    for (int guard = 0; D.ex && guard < 1000000; guard++) {
        uint32_t op = D.prog[D.pc];
        uint8_t next_pc = (uint8_t)(D.pc + 1);
        int jump = exec_op(s, op);
        if (delay_target >= 0) {
            D.pc = (uint8_t)delay_target;
            delay_target = -1;
        } else if ((op >> 28) == 0xD) {
            /* JMP has a 1-instruction delay slot */
            D.pc = next_pc;
            delay_target = jump;
        } else if (jump >= 0) {
            /* BTM / LPS / MVI imm,PC */
            D.pc = (uint8_t)jump;
        } else {
            D.pc = next_pc;
        }
    }
    D.ex = 0;
}

void scu_dsp_write(saturn_t *s, uint32_t off, uint32_t v)
{
    switch (off & 0xFC) {
    case 0x80:
        if (v & 0x8000) D.pc = (uint8_t)v;
        if (v & 0x10000) { D.ex = 1; run(s); }
        break;
    case 0x84: D.prog[D.pc++] = v; break;
    case 0x88: D.pda = (uint8_t)v; break;
    case 0x8C: D.data[(D.pda >> 6) & 3][D.pda & 63] = v; D.pda = (uint8_t)((D.pda & 0xC0) | ((D.pda + 1) & 63)); break;
    default: break;
    }
}

uint32_t scu_dsp_read(saturn_t *s, uint32_t off)
{
    switch (off & 0xFC) {
    case 0x80: {
        uint32_t v = (uint32_t)D.v_f << 23 | (uint32_t)D.end_flag << 22 | (uint32_t)D.s_f << 21 | (uint32_t)D.z_f << 20 |
                     (uint32_t)D.c_f << 19 | (uint32_t)D.ex << 16 | D.pc;
        D.end_flag = 0;
        return v;
    }
    case 0x8C: {
        uint32_t v = D.data[(D.pda >> 6) & 3][D.pda & 63];
        D.pda = (uint8_t)((D.pda & 0xC0) | ((D.pda + 1) & 63));
        return v;
    }
    default: return 0;
    }
}
