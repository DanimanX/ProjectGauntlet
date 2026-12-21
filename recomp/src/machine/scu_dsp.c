/* FireHearth recomp: the SCU DSP (pre-decoded threaded execution engine).
 *
 * Ports (0x25FE0080..8C): PPAF control/status (EX bit 16 starts the program, LE bit 15 loads
 * the PC from bits 7..0; reads give V E S Z C T0 in bits 23..18, EX, PC), PPD program RAM
 * (writes at the PC, which advances), PDA data RAM address (bank in bits 7..6), PDD data RAM
 * data. A started program runs to END/ENDI at once; its DMA transfers complete immediately. */
#include "saturn.h"
#include <string.h>

#define D (s->scu.dsp)

enum {
    DSP_NOP = 0,
    DSP_LOAD_P,         /* alu=0, p = M[x_bank] */
    DSP_SET_CT,         /* alu=0, ct[d1_dst] = imm */
    DSP_AND_TEST,       /* alu=1 (AND), flags only */
    DSP_MAC,            /* alu=6 (AD2), MUL->P, ALU->A, load X & Y, optional set CT */
    DSP_MAC_END,        /* alu=6 (AD2), MUL->P, CLR A, load X & Y, store ALL -> M[d1_dst] */
    DSP_AND_OR_ST,      /* alu=1|2, store ALL -> M[d1_dst], optional load A from M[y_bank] */
    DSP_RL8,            /* alu=15 (RL8), ALU->A, optional load P from M[x_bank], optional set CT */
    DSP_ALU_GEN,        /* general ALU / parallel move */
    DSP_MVI,            /* immediate move */
    DSP_DMA,            /* DMA transfer */
    DSP_JMP_U,          /* unconditional JMP (with 1-slot delay) */
    DSP_JMP_NZ,         /* JMP !Z (with 1-slot delay) */
    DSP_JMP_C,          /* general conditional JMP (with 1-slot delay) */
    DSP_BTM,            /* loop bottom */
    DSP_LPS,            /* repeat next instruction */
    DSP_END,            /* END / ENDI */
    DSP_KIND_COUNT
};

typedef struct {
    uint8_t kind;
    uint8_t next_pc;    /* next non-NOP instruction after this one */
    uint8_t alu_op;     /* ALU op (0..15) / DMA flags / END irq flag */
    uint8_t x_info;     /* bit7: x_load, bits6..5: p_sel, bits2..0: x_src */
    uint8_t y_info;     /* bit7: y_load, bits6..5: a_sel, bits2..0: y_src */
    uint8_t d1_mode;    /* D1 mode (0..3) / MVI is_cond / RL8 flags */
    uint8_t d1_dst;     /* D1/MVI dest (0..15) / DMA bank / JMP target */
    uint8_t d1_src;     /* D1 src (0..15) / MVI/JMP cond / DMA add_step */
    uint8_t inc_mask;   /* precomputed 4-bit ct[0..3] post-increment mask */
    uint32_t imm;       /* MVI/D1 immediate or raw DMA op */
#ifdef __GNUC__
    const void *handler;
#endif
} dsp_dec_t;

static dsp_dec_t g_dec[256];
static uint32_t g_dec_prog[256];
static int g_dec_valid;

static inline int64_t sx48(int64_t v) { return (int64_t)((uint64_t)v << 16) >> 16; }

static inline uint32_t bswap32_rd(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    return __builtin_bswap32(v);
#else
    return v;
#endif
}

static inline void bswap32_wr(uint8_t *p, uint32_t v)
{
#if defined(__BYTE_ORDER__) && __BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__
    v = __builtin_bswap32(v);
#endif
    memcpy(p, &v, 4);
}

static void decode_prog(const uint32_t prog[256], const void *const *jt)
{
    static const uint8_t addv[8] = {0, 1, 2, 4, 8, 16, 32, 64};
    for (int i = 0; i < 256; i++) {
        uint32_t op = prog[i];
        dsp_dec_t d;
        memset(&d, 0, sizeof d);
        switch (op >> 30) {
        case 0: {
            uint8_t alu_op = (uint8_t)((op >> 26) & 0xF);
            uint8_t x_load = (uint8_t)((op >> 25) & 1);
            uint8_t p_sel  = (uint8_t)((op >> 23) & 3);
            uint8_t x_src  = (uint8_t)((op >> 20) & 7);
            uint8_t y_load = (uint8_t)((op >> 19) & 1);
            uint8_t a_sel  = (uint8_t)((op >> 17) & 3);
            uint8_t y_src  = (uint8_t)((op >> 14) & 7);
            uint8_t d1_mode = (uint8_t)((op >> 12) & 3);
            uint8_t d1_dst  = (uint8_t)((op >> 8) & 0xF);
            uint8_t d1_src  = (uint8_t)(op & 0xF);
            uint8_t inc = 0;
            if ((x_load || p_sel == 3) && (x_src & 4)) inc |= (uint8_t)(1u << (x_src & 3));
            if ((y_load || a_sel == 3) && (y_src & 4)) inc |= (uint8_t)(1u << (y_src & 3));
            if (d1_mode == 3 && d1_src < 8 && (d1_src & 4)) inc |= (uint8_t)(1u << (d1_src & 3));
            if (d1_mode == 1 || d1_mode == 3) {
                if (d1_dst < 4) inc |= (uint8_t)(1u << d1_dst);
                else if (d1_dst >= 12) inc &= (uint8_t)~(1u << (d1_dst - 12));
            }
            d.alu_op = alu_op;
            d.x_info = (uint8_t)((x_load << 7) | (p_sel << 5) | x_src);
            d.y_info = (uint8_t)((y_load << 7) | (a_sel << 5) | y_src);
            d.d1_mode = d1_mode;
            d.d1_dst = d1_dst;
            d.d1_src = d1_src;
            d.inc_mask = inc;
            d.imm = (uint32_t)(int32_t)(int8_t)(op & 0xFF);

            const int d1_none = (d1_mode == 0 || d1_mode == 2);
            const int d1_set_ct = (d1_mode == 1 && d1_dst >= 12);
            if (!alu_op && !x_load && p_sel < 2 && !y_load && !a_sel && d1_none) {
                d.kind = DSP_NOP;
            } else if (!alu_op && !x_load && p_sel == 3 && !y_load && !a_sel && d1_none) {
                d.kind = DSP_LOAD_P;
            } else if (!alu_op && !x_load && p_sel < 2 && !y_load && !a_sel && d1_set_ct) {
                d.kind = DSP_SET_CT;
                d.d1_dst = (uint8_t)(d1_dst - 12);
                d.imm &= 63u;
            } else if (alu_op == 1 && !x_load && p_sel < 2 && !y_load && !a_sel && d1_none) {
                d.kind = DSP_AND_TEST;
            } else if (alu_op == 6 && x_load && p_sel == 2 && y_load && a_sel == 2 && (d1_none || d1_set_ct)) {
                d.kind = DSP_MAC;
                if (d1_set_ct) { d.d1_dst = (uint8_t)(d1_dst - 12); d.imm &= 63u; }
            } else if (alu_op == 6 && x_load && p_sel == 2 && y_load && a_sel == 1 &&
                       d1_mode == 3 && d1_dst < 4 && d1_src == 9) {
                d.kind = DSP_MAC_END;
            } else if ((alu_op == 1 || alu_op == 2) && !x_load && p_sel < 2 && !y_load &&
                       (a_sel == 0 || a_sel == 3) && d1_mode == 3 && d1_dst < 4 && d1_src == 9) {
                d.kind = DSP_AND_OR_ST;
            } else if (alu_op == 15 && !x_load && (p_sel == 0 || p_sel == 1 || p_sel == 3) &&
                       !y_load && a_sel == 2 && (d1_none || d1_set_ct)) {
                d.kind = DSP_RL8;
                if (d1_set_ct) { d.d1_dst = (uint8_t)(d1_dst - 12); d.imm &= 63u; }
            } else {
                d.kind = DSP_ALU_GEN;
            }
            break;
        }
        case 2: {
            uint8_t dst = (uint8_t)((op >> 26) & 0xF);
            uint8_t is_cond = (uint8_t)((op >> 25) & 1);
            uint8_t c = (uint8_t)((op >> 19) & 0x3F);
            uint32_t imm = is_cond ? (uint32_t)((int32_t)(op << 13) >> 13)
                                   : (uint32_t)((int32_t)(op << 7) >> 7);
            if (is_cond) {
                int bits = c & 0xF;
                if (bits == 0) is_cond = 0;
                else if (bits == 8) {
                    if (c & 0x20) { d.kind = DSP_NOP; break; }
                    is_cond = 0;
                }
            }
            d.kind = DSP_MVI;
            d.d1_mode = is_cond;
            d.d1_dst = dst;
            d.d1_src = c;
            d.imm = imm;
            break;
        }
        default:
            switch ((op >> 28) & 3) {
            case 0:
                d.kind = DSP_DMA;
                d.alu_op = (uint8_t)(((op >> 12) & 1) | (((op >> 14) & 1) << 1) | (((op >> 13) & 1) << 2));
                d.d1_dst = (uint8_t)((op >> 8) & 7);
                d.d1_src = addv[(op >> 15) & 7];
                d.imm = op;
                break;
            case 1: {
                uint8_t c7 = (uint8_t)((op >> 19) & 0x7F);
                uint8_t c6 = c7 & 0x3F;
                d.d1_dst = (uint8_t)(op & 0xFF);
                if (c7 == 0 || (c6 & 0xF) == 0) {
                    d.kind = DSP_JMP_U;
                } else if ((c6 & 0xF) == 8) {
                    if (c6 & 0x20) d.kind = DSP_NOP;
                    else d.kind = DSP_JMP_U;
                } else if (c6 == 0x01) {
                    d.kind = DSP_JMP_NZ;
                } else {
                    d.kind = DSP_JMP_C;
                    d.d1_src = c6;
                }
                break;
            }
            case 2:
                d.kind = ((op >> 27) & 1) ? DSP_LPS : DSP_BTM;
                break;
            default:
                d.kind = DSP_END;
                d.alu_op = (uint8_t)((op >> 27) & 1);
                break;
            }
            break;
        }
#ifdef __GNUC__
        d.handler = jt[d.kind];
#else
        (void)jt;
#endif
        g_dec[i] = d;
    }
    for (int i = 0; i < 256; i++) {
        uint8_t npc = (uint8_t)(i + 1);
        for (int k = 0; k < 16 && g_dec[npc].kind == DSP_NOP && npc != (uint8_t)i; k++)
            npc = (uint8_t)(npc + 1);
        g_dec[i].next_pc = npc;
    }
    memcpy(g_dec_prog, prog, sizeof g_dec_prog);
    g_dec_valid = 1;
}

static inline int eval_cond(int c, int z_f, int s_f, int c_f)
{
    if (!(c & 0xF)) return 1;
    int f = ((c & 1) && z_f) || ((c & 2) && s_f) || ((c & 4) && c_f);
    return (c & 0x20) ? f : !f;
}

static void do_dma(saturn_t *s, const dsp_dec_t *d, uint8_t ct[4], uint32_t *ra0_p, uint32_t *wa0_p)
{
    const uint32_t op = d->imm;
    const int to_d0 = d->alu_op & 1;
    const int hold = (d->alu_op >> 1) & 1;
    const int from_reg = (d->alu_op >> 2) & 1;
    const int bank = d->d1_dst;
    const uint32_t add = d->d1_src;
    uint32_t n;
    int inc_bank = -1;
    if (from_reg) {
        int src = (int)(op & 7);
        int b = src & 3;
        n = D.data[b][ct[b] & 63];
        if (src & 4) inc_bank = b;
    } else {
        n = op & 0xFF;
    }
    if (to_d0) {                                     /* data RAM -> D0 at WA0 */
        uint32_t a = (*wa0_p) << 2;
        const int b = bank & 3;
        const uint32_t step = add ? (add < 4 ? 4u : add) : 0u;
        uint32_t pa = a & 0x07FFFFFFu;
        uint8_t cti = ct[b] & 63;
        const uint32_t *src_bank = D.data[b];
        if (pa >= 0x06000000u && (pa & 0xFFFFFu) + n * step <= 0x100000u) {
            uint8_t *wram = s->wram_hi;
            uint32_t off = pa & 0xFFFFFu;
            uint32_t p0 = off >> 12;
            for (uint32_t i = 0; i < n; i++) {
                bswap32_wr(wram + off, src_bank[cti]);
                cti = (uint8_t)((cti + 1) & 63);
                off += step;
            }
            if (n > 0) {
                uint32_t p1 = ((off - step) & 0xFFFFFu) >> 12;
                for (uint32_t pg = p0; pg <= p1; pg++) s->wram_hi_gen[pg & 0xFFu]++;
            }
            a += n * step;
        } else {
            int bbus = ((a & 0x0FFFFFFFu) >= 0x05A00000u && (a & 0x0FFFFFFFu) < 0x05FE0000u);
            for (uint32_t i = 0; i < n; i++) {
                uint32_t v = src_bank[cti];
                cti = (uint8_t)((cti + 1) & 63);
                if (bbus) { sat_wr16(s, a, (uint16_t)(v >> 16)); sat_wr16(s, a + 2, (uint16_t)v); a += step; }
                else { sat_wr32(s, a, v); a += step; }
            }
        }
        ct[b] = cti;
        if (!hold) *wa0_p = (a >> 2) & 0x01FFFFFFu;
    } else {                                         /* D0 at RA0 -> data RAM or program RAM */
        uint32_t a = (*ra0_p) << 2;
        uint32_t pa = a & 0x07FFFFFFu;
        if (bank < 4) {
            uint8_t cti = ct[bank] & 63;
            uint32_t *dst_bank = D.data[bank];
            if (pa >= 0x06000000u && (pa & 0xFFFFFu) + n * 4u <= 0x100000u) {
                const uint8_t *wram = s->wram_hi + (pa & 0xFFFFFu);
                for (uint32_t i = 0; i < n; i++) {
                    dst_bank[cti] = bswap32_rd(wram + i * 4u);
                    cti = (uint8_t)((cti + 1) & 63);
                }
                a += n * 4u;
            } else {
                for (uint32_t i = 0; i < n; i++) {
                    dst_bank[cti] = sat_rd32(s, a);
                    cti = (uint8_t)((cti + 1) & 63);
                    a += 4;
                }
            }
            ct[bank] = cti;
        } else {
            for (uint32_t i = 0; i < n; i++) {
                D.prog[i & 255] = sat_rd32(s, a);
                a += 4;
            }
            g_dec_valid = 0;
        }
        if (!hold) *ra0_p = (a >> 2) & 0x01FFFFFFu;
    }
    if (inc_bank >= 0) ct[inc_bank] = (uint8_t)((ct[inc_bank] + 1) & 63);
}

#define APPLY_INC(mask) do { \
    uint8_t _im = (mask); \
    if (_im) { \
        if (_im & 1) ct[0] = (uint8_t)((ct[0] + 1) & 63); \
        if (_im & 2) ct[1] = (uint8_t)((ct[1] + 1) & 63); \
        if (_im & 4) ct[2] = (uint8_t)((ct[2] + 1) & 63); \
        if (_im & 8) ct[3] = (uint8_t)((ct[3] + 1) & 63); \
    } \
} while (0)

#define DWRITE(dst, val) do { \
    uint32_t _dv = (val); \
    switch (dst) { \
    case 0: case 1: case 2: case 3: data[dst][ct[dst]] = _dv; break; \
    case 4: rx = _dv; break; \
    case 5: p = (int32_t)_dv; break; \
    case 6: ra0 = _dv & 0x01FFFFFFu; break; \
    case 7: wa0 = _dv & 0x01FFFFFFu; break; \
    case 10: lop = (uint16_t)(_dv & 0xFFF); break; \
    case 11: top = (uint8_t)_dv; break; \
    case 12: case 13: case 14: case 15: ct[(dst) - 12] = (uint8_t)(_dv & 63); break; \
    default: break; \
    } \
} while (0)

#define EXEC_ALU_GEN(dp) do { \
    const dsp_dec_t *_d = (dp); \
    int64_t _alu = a; \
    if (_d->alu_op) { \
        uint32_t _acl = (uint32_t)a, _pl = (uint32_t)p, _r = _acl; \
        int _set = 1; \
        switch (_d->alu_op) { \
        case 1: _r = _acl & _pl; c_f = 0; break; \
        case 2: _r = _acl | _pl; c_f = 0; break; \
        case 3: _r = _acl ^ _pl; c_f = 0; break; \
        case 4: { uint64_t _t = (uint64_t)_acl + _pl; _r = (uint32_t)_t; c_f = (int)(_t >> 32); break; } \
        case 5: { uint64_t _t = (uint64_t)_acl - _pl; _r = (uint32_t)_t; c_f = (int)((_t >> 32) & 1); break; } \
        case 6: { \
            int64_t _t = sx48(a) + sx48(p); \
            c_f = (int)(((uint64_t)_t >> 48) & 1); \
            _alu = sx48(_t); \
            z_f = (_alu == 0); s_f = (_alu < 0); _set = 0; \
            break; \
        } \
        case 8: c_f = (int)(_acl & 1); _r = (uint32_t)((int32_t)_acl >> 1); break; \
        case 9: c_f = (int)(_acl & 1); _r = _acl >> 1 | _acl << 31; break; \
        case 10: c_f = (int)(_acl >> 31); _r = _acl << 1; break; \
        case 11: c_f = (int)(_acl >> 31); _r = _acl << 1 | _acl >> 31; break; \
        case 15: c_f = (int)((_acl >> 24) & 1); _r = _acl << 8 | _acl >> 24; break; \
        default: _set = 0; break; \
        } \
        if (_set) { _alu = (a & ~(int64_t)0xFFFFFFFF) | _r; z_f = (_r == 0); s_f = ((int32_t)_r < 0); } \
    } \
    const uint8_t _xi = _d->x_info, _yi = _d->y_info; \
    const int _ps = (_xi >> 5) & 3; \
    int64_t _prod = (_ps == 2) ? sx48((int64_t)(int32_t)rx * (int32_t)ry) : 0; \
    if (_xi & 0x80) rx = data[_xi & 3][ct[_xi & 3]]; \
    if (_ps == 2) p = _prod; \
    else if (_ps == 3) p = (int32_t)data[_xi & 3][ct[_xi & 3]]; \
    const int _as = (_yi >> 5) & 3; \
    if (_yi & 0x80) ry = data[_yi & 3][ct[_yi & 3]]; \
    if (_as == 1) a = 0; \
    else if (_as == 2) a = _alu; \
    else if (_as == 3) a = (int32_t)data[_yi & 3][ct[_yi & 3]]; \
    if (_d->d1_mode == 1) { \
        DWRITE(_d->d1_dst, _d->imm); \
    } else if (_d->d1_mode == 3) { \
        uint32_t _v = _d->d1_src < 8 ? data[_d->d1_src & 3][ct[_d->d1_src & 3]] : \
                      _d->d1_src == 9 ? (uint32_t)_alu : _d->d1_src == 10 ? (uint32_t)(_alu >> 16) : 0; \
        DWRITE(_d->d1_dst, _v); \
    } \
    APPLY_INC(_d->inc_mask); \
} while (0)

#define EXEC_DELAY_SLOT(dp) do { \
    const dsp_dec_t *_ds = (dp); \
    switch (_ds->kind) { \
    case DSP_NOP: break; \
    case DSP_LOAD_P: { \
        int _xb = _ds->x_info & 3; \
        p = (int32_t)data[_xb][ct[_xb]]; \
        if (_ds->inc_mask) ct[_xb] = (uint8_t)((ct[_xb] + 1) & 63); \
        break; \
    } \
    case DSP_SET_CT: \
        ct[_ds->d1_dst] = (uint8_t)_ds->imm; \
        break; \
    case DSP_AND_TEST: { \
        uint32_t _r = (uint32_t)a & (uint32_t)p; \
        c_f = 0; z_f = (_r == 0); s_f = ((int32_t)_r < 0); \
        break; \
    } \
    case DSP_AND_OR_ST: { \
        uint32_t _acl = (uint32_t)a, _pl = (uint32_t)p; \
        uint32_t _r = (_ds->alu_op == 1) ? (_acl & _pl) : (_acl | _pl); \
        c_f = 0; z_f = (_r == 0); s_f = ((int32_t)_r < 0); \
        if (_ds->y_info & 0x60) a = (int32_t)data[_ds->y_info & 3][ct[_ds->y_info & 3]]; \
        data[_ds->d1_dst][ct[_ds->d1_dst]] = _r; \
        APPLY_INC(_ds->inc_mask); \
        break; \
    } \
    case DSP_RL8: { \
        uint32_t _acl = (uint32_t)a; \
        c_f = (int)((_acl >> 24) & 1); \
        uint32_t _r = (_acl << 8) | (_acl >> 24); \
        z_f = (_r == 0); s_f = ((int32_t)_r < 0); \
        if ((_ds->x_info & 0x60) == 0x60) p = (int32_t)data[_ds->x_info & 3][ct[_ds->x_info & 3]]; \
        a = (a & ~(int64_t)0xFFFFFFFF) | _r; \
        if (_ds->d1_mode == 1) ct[_ds->d1_dst] = (uint8_t)_ds->imm; \
        APPLY_INC(_ds->inc_mask); \
        break; \
    } \
    case DSP_DMA: \
        do_dma(s, _ds, ct, &ra0, &wa0); \
        if (!g_dec_valid) decode_prog(D.prog, jt); \
        break; \
    case DSP_MVI: \
        if (!_ds->d1_mode || eval_cond(_ds->d1_src, z_f, s_f, c_f)) { \
            if (_ds->d1_dst != 12) { \
                DWRITE(_ds->d1_dst, _ds->imm); \
                if (_ds->d1_dst < 4) ct[_ds->d1_dst] = (uint8_t)((ct[_ds->d1_dst] + 1) & 63); \
            } \
        } \
        break; \
    default: \
        EXEC_ALU_GEN(_ds); \
        break; \
    } \
} while (0)

static void run(saturn_t *s)
{
#ifdef __GNUC__
    static const void *const jt[DSP_KIND_COUNT] = {
        &&L_NOP, &&L_LOAD_P, &&L_SET_CT, &&L_AND_TEST,
        &&L_MAC, &&L_MAC_END, &&L_AND_OR_ST, &&L_RL8,
        &&L_ALU_GEN, &&L_MVI, &&L_DMA,
        &&L_JMP_U, &&L_JMP_NZ, &&L_JMP_C,
        &&L_BTM, &&L_LPS, &&L_END
    };
#else
    const void *const *jt = NULL;
#endif
    if (!g_dec_valid || memcmp(g_dec_prog, D.prog, sizeof g_dec_prog) != 0)
        decode_prog(D.prog, jt);

    uint32_t (*const data)[64] = D.data;
    int64_t a = D.a, p = D.p;
    uint32_t rx = D.rx, ry = D.ry, ra0 = D.ra0, wa0 = D.wa0;
    uint16_t lop = D.lop;
    uint8_t top = D.top, pc = D.pc;
    uint8_t ct[4] = { (uint8_t)(D.ct[0] & 63), (uint8_t)(D.ct[1] & 63),
                      (uint8_t)(D.ct[2] & 63), (uint8_t)(D.ct[3] & 63) };
    int z_f = D.z_f, s_f = D.s_f, c_f = D.c_f;
    int guard = 1000000;
    const dsp_dec_t *d;

#ifdef __GNUC__
#define DISPATCH() do { if (__builtin_expect(--guard < 0, 0)) goto L_DONE; d = &g_dec[pc]; goto *d->handler; } while (0)
    DISPATCH();

L_NOP:
    pc = d->next_pc;
    DISPATCH();

L_LOAD_P: {
    int xb = d->x_info & 3;
    p = (int32_t)data[xb][ct[xb]];
    if (d->inc_mask) ct[xb] = (uint8_t)((ct[xb] + 1) & 63);
    pc = d->next_pc;
    DISPATCH();
}

L_SET_CT:
    ct[d->d1_dst] = (uint8_t)d->imm;
    pc = d->next_pc;
    DISPATCH();

L_AND_TEST: {
    uint32_t r = (uint32_t)a & (uint32_t)p;
    c_f = 0; z_f = (r == 0); s_f = ((int32_t)r < 0);
    pc = d->next_pc;
    DISPATCH();
}

L_MAC: {
    for (;;) {
        int64_t t = sx48(a) + sx48(p);
        c_f = (int)(((uint64_t)t >> 48) & 1);
        a = sx48(t);
        z_f = (a == 0); s_f = (a < 0);
        p = sx48((int64_t)(int32_t)rx * (int32_t)ry);
        rx = data[d->x_info & 3][ct[d->x_info & 3]];
        ry = data[d->y_info & 3][ct[d->y_info & 3]];
        if (d->d1_mode == 1) ct[d->d1_dst] = (uint8_t)d->imm;
        APPLY_INC(d->inc_mask);
        pc = d->next_pc;
        d = &g_dec[pc];
        if (d->kind != DSP_MAC || --guard < 0) break;
    }
    if (__builtin_expect(guard < 0, 0)) goto L_DONE;
    goto *d->handler;
}

L_MAC_END: {
    int64_t t = sx48(a) + sx48(p);
    c_f = (int)(((uint64_t)t >> 48) & 1);
    int64_t alu = sx48(t);
    z_f = (alu == 0); s_f = (alu < 0);
    p = sx48((int64_t)(int32_t)rx * (int32_t)ry);
    rx = data[d->x_info & 3][ct[d->x_info & 3]];
    ry = data[d->y_info & 3][ct[d->y_info & 3]];
    a = 0;
    data[d->d1_dst][ct[d->d1_dst]] = (uint32_t)alu;
    APPLY_INC(d->inc_mask);
    pc = d->next_pc;
    DISPATCH();
}

L_AND_OR_ST: {
    uint32_t acl = (uint32_t)a, pl = (uint32_t)p;
    uint32_t r = (d->alu_op == 1) ? (acl & pl) : (acl | pl);
    c_f = 0; z_f = (r == 0); s_f = ((int32_t)r < 0);
    if (d->y_info & 0x60) a = (int32_t)data[d->y_info & 3][ct[d->y_info & 3]];
    data[d->d1_dst][ct[d->d1_dst]] = r;
    APPLY_INC(d->inc_mask);
    pc = d->next_pc;
    DISPATCH();
}

L_RL8: {
    uint32_t acl = (uint32_t)a;
    c_f = (int)((acl >> 24) & 1);
    uint32_t r = (acl << 8) | (acl >> 24);
    z_f = (r == 0); s_f = ((int32_t)r < 0);
    if ((d->x_info & 0x60) == 0x60) p = (int32_t)data[d->x_info & 3][ct[d->x_info & 3]];
    a = (a & ~(int64_t)0xFFFFFFFF) | r;
    if (d->d1_mode == 1) ct[d->d1_dst] = (uint8_t)d->imm;
    APPLY_INC(d->inc_mask);
    pc = d->next_pc;
    DISPATCH();
}

L_ALU_GEN:
    EXEC_ALU_GEN(d);
    pc = d->next_pc;
    DISPATCH();

L_MVI:
    if (!d->d1_mode || eval_cond(d->d1_src, z_f, s_f, c_f)) {
        if (d->d1_dst == 12) {
            top = (uint8_t)(pc + 1);
            pc = (uint8_t)(d->imm & 0xFF);
            DISPATCH();
        }
        DWRITE(d->d1_dst, d->imm);
        if (d->d1_dst < 4) ct[d->d1_dst] = (uint8_t)((ct[d->d1_dst] + 1) & 63);
    }
    pc = d->next_pc;
    DISPATCH();

L_DMA:
    do_dma(s, d, ct, &ra0, &wa0);
    if (!g_dec_valid) decode_prog(D.prog, jt);
    pc = d->next_pc;
    DISPATCH();

L_JMP_U: {
    uint8_t tgt = d->d1_dst;
    uint8_t ds_pc = (uint8_t)(pc + 1);
    EXEC_DELAY_SLOT(&g_dec[ds_pc]);
    guard--;
    pc = tgt;
    DISPATCH();
}

L_JMP_NZ: {
    int take = !z_f;
    uint8_t tgt = d->d1_dst;
    uint8_t ds_pc = (uint8_t)(pc + 1);
    EXEC_DELAY_SLOT(&g_dec[ds_pc]);
    guard--;
    pc = take ? tgt : (uint8_t)(pc + 2);
    DISPATCH();
}

L_JMP_C: {
    int take = eval_cond(d->d1_src, z_f, s_f, c_f);
    uint8_t tgt = d->d1_dst;
    uint8_t ds_pc = (uint8_t)(pc + 1);
    EXEC_DELAY_SLOT(&g_dec[ds_pc]);
    guard--;
    pc = take ? tgt : (uint8_t)(pc + 2);
    DISPATCH();
}

L_BTM:
    if (lop) { lop--; pc = top; }
    else pc++;
    DISPATCH();

L_LPS: {
    const dsp_dec_t *nd = &g_dec[(uint8_t)(pc + 1)];
    while (lop) {
        lop--;
        EXEC_DELAY_SLOT(nd);
    }
    pc = (uint8_t)(pc + 2);
    DISPATCH();
}

L_END:
    D.end_flag = 1;
    if (d->alu_op) scu_raise(s, SCU_DSP);
    pc++;

L_DONE:
#undef DISPATCH
#else
    while (--guard >= 0) {
        d = &g_dec[pc];
        if (d->kind == DSP_END) {
            D.end_flag = 1;
            if (d->alu_op) scu_raise(s, SCU_DSP);
            pc++;
            break;
        } else if (d->kind == DSP_JMP_U || d->kind == DSP_JMP_NZ || d->kind == DSP_JMP_C) {
            int take = (d->kind == DSP_JMP_U) ? 1 :
                       (d->kind == DSP_JMP_NZ) ? !z_f : eval_cond(d->d1_src, z_f, s_f, c_f);
            uint8_t tgt = d->d1_dst;
            EXEC_DELAY_SLOT(&g_dec[(uint8_t)(pc + 1)]);
            guard--;
            pc = take ? tgt : (uint8_t)(pc + 2);
        } else if (d->kind == DSP_BTM) {
            if (lop) { lop--; pc = top; } else pc++;
        } else if (d->kind == DSP_LPS) {
            const dsp_dec_t *nd = &g_dec[(uint8_t)(pc + 1)];
            while (lop) { lop--; EXEC_DELAY_SLOT(nd); }
            pc = (uint8_t)(pc + 2);
        } else if (d->kind == DSP_MVI && d->d1_dst == 12 &&
                   (!d->d1_mode || eval_cond(d->d1_src, z_f, s_f, c_f))) {
            top = (uint8_t)(pc + 1);
            pc = (uint8_t)(d->imm & 0xFF);
        } else {
            EXEC_DELAY_SLOT(d);
            pc++;
        }
    }
#endif

    D.a = a; D.p = p; D.rx = rx; D.ry = ry; D.ra0 = ra0; D.wa0 = wa0;
    D.lop = lop; D.top = top; D.pc = pc;
    D.ct[0] = ct[0]; D.ct[1] = ct[1]; D.ct[2] = ct[2]; D.ct[3] = ct[3];
    D.z_f = z_f; D.s_f = s_f; D.c_f = c_f;
    D.ex = 0;
}

void scu_dsp_write(saturn_t *s, uint32_t off, uint32_t v)
{
    switch (off & 0xFC) {
    case 0x80:
        if (v & 0x8000) D.pc = (uint8_t)v;
        if (v & 0x10000) { D.ex = 1; run(s); }
        break;
    case 0x84: D.prog[D.pc++] = v; g_dec_valid = 0; break;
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
