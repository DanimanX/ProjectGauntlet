#include <stdio.h>
/* FireHearth recomp: SMPC (System Manager & Peripheral Control).
 *
 * Registers sit on odd byte addresses (IREG0 at +0x01, COMREG +0x1F, OREG0 +0x21, SR +0x61,
 * SF +0x63). INTBACK returns the status block (SR bit7 = 0) and, after the game toggles the
 * IREG0 continue bit, the peripheral block (SR bit7 = 1), each followed by an SMPC interrupt,
 * which is what the game's handler at 0x060AA0F2 expects. Port 1 always has a standard pad; port 2 only once the host drives it. */
#include "saturn.h"

#include <string.h>
#include <time.h>

enum { CMD_MSHON = 0x00, CMD_SSHON = 0x02, CMD_SSHOFF = 0x03, CMD_SNDON = 0x06, CMD_SNDOFF = 0x07,
       CMD_CDON = 0x08, CMD_CDOFF = 0x09, CMD_SYSRES = 0x0D, CMD_CKCHG352 = 0x0E, CMD_CKCHG320 = 0x0F,
       CMD_INTBACK = 0x10, CMD_SETTIME = 0x16, CMD_SETSMEM = 0x17, CMD_NMIREQ = 0x18,
       CMD_RESENAB = 0x19, CMD_RESDISA = 0x1A };

void smpc_reset(saturn_t *s)
{
    smpc_t *m = &s->smpc;
    memset(m, 0, sizeof *m);
    m->pad[0] = m->pad[1] = 0xFFFF;
    m->sr = 0x80;
}

static uint8_t bcd(int v) { return (uint8_t)((v / 10) << 4 | (v % 10)); }

static void fill_status(saturn_t *s)
{
    smpc_t *m = &s->smpc;
    time_t t = time(NULL);
    struct tm tmv;
#ifdef _WIN32
    localtime_s(&tmv, &t);
#else
    localtime_r(&t, &tmv);
#endif
    int year = tmv.tm_year + 1900;
    memset(m->oreg, 0, sizeof m->oreg);
    m->oreg[0] = (uint8_t)(0x80 | (m->resd ? 0x40 : 0));  /* STE: clock set */
    m->oreg[1] = bcd(year / 100);
    m->oreg[2] = bcd(year % 100);
    m->oreg[3] = (uint8_t)(tmv.tm_wday << 4 | (tmv.tm_mon + 1));
    m->oreg[4] = bcd(tmv.tm_mday);
    m->oreg[5] = bcd(tmv.tm_hour);
    m->oreg[6] = bcd(tmv.tm_min);
    m->oreg[7] = bcd(tmv.tm_sec);
    m->oreg[8] = 0;                                       /* no cartridge */
    m->oreg[9] = 4;                                       /* area: North America */
    m->oreg[10] = (uint8_t)(0x34 | (m->clock352 ? 0x40 : 0));
    m->oreg[11] = 0;
    memcpy(&m->oreg[12], m->smem, 4);
    m->oreg[31] = CMD_INTBACK;
}

static void fill_peripherals(saturn_t *s)
{
    smpc_t *m = &s->smpc;
    int o = 0;
    memset(m->oreg, 0, sizeof m->oreg);
    for (int port = 0; port < 2; port++) {
        if (port > 0 && !m->pad_connected[port]) {
            m->oreg[o++] = 0xF0;                          /* direct connection, nothing plugged in */
            continue;
        }
        m->oreg[o++] = 0xF1;                              /* direct connection, one peripheral */
        m->oreg[o++] = 0x02;                              /* standard pad, 2 data bytes */
        m->oreg[o++] = (uint8_t)(m->pad[port] >> 8);
        m->oreg[o++] = (uint8_t)m->pad[port];
    }
    m->oreg[31] = CMD_INTBACK;
}

static void finish_command(saturn_t *s)
{
    smpc_t *m = &s->smpc;
    switch (m->comreg) {
    case CMD_INTBACK: {
        int status = m->ireg[0] & 1, pen = (m->ireg[1] & 0x08) != 0;
        if (m->intback_phase == 1) {                      /* continue: peripheral data */
            fill_peripherals(s);
            m->sr = 0xC0;
            m->intback_pending_periph = 0;
            m->intback_phase = 0;
        } else if (status) {
            fill_status(s);
            m->sr = (uint8_t)(0x40 | (pen ? 0x20 : 0));
            m->intback_pending_periph = pen;
        } else {
            fill_peripherals(s);
            m->sr = 0xC0;
            m->intback_pending_periph = 0;
        }
        m->sf = 0;
        scu_raise(s, SCU_SMPC);
        return;
    }
    case CMD_SSHON:
        if (s->real_bios) {
            sh2_reset(&s->ssh2);
            s->slave_on = 1;
        } else {
            uint32_t entry = sat_rd32(s, 0x06000250);
            sh2_reset(&s->ssh2);
            s->ssh2.pc = entry ? entry : 0x00000420u;
            s->ssh2.r[15] = 0x06001000u;
            s->ssh2.vbr = 0x06000400u;
            s->ssh2.sr = 0x000000F0u;
            s->slave_on = 1;
        }
        break;
    case CMD_SSHOFF: s->slave_on = 0; break;
    case CMD_SNDON: scsp_set_68k(s, 1); break;
    case CMD_SNDOFF: scsp_set_68k(s, 0); break;
    case CMD_CKCHG352: m->clock352 = 1; s->cycles_per_line = 1815; sh2_frt_input_capture(&s->msh2); break;
    case CMD_CKCHG320: m->clock352 = 0; s->cycles_per_line = 1701; sh2_frt_input_capture(&s->msh2); break;
    case CMD_SETSMEM: memcpy(m->smem, m->ireg, 4); break;
    case CMD_RESENAB: m->resd = 0; break;
    case CMD_RESDISA: m->resd = 1; break;
    default: break;
    }
    m->oreg[31] = m->comreg;
    m->sf = 0;
}

void smpc_line(saturn_t *s)
{
    smpc_t *m = &s->smpc;
    if (m->busy_lines > 0 && --m->busy_lines == 0) finish_command(s);
}

uint8_t smpc_read(saturn_t *s, uint32_t off)
{
    smpc_t *m = &s->smpc;
    off &= 0x7F;
    if (off >= 0x21 && off <= 0x5F) return m->oreg[(off - 0x21) >> 1];
    switch (off) {
    case 0x61: return m->sr;
    case 0x63: return m->sf;
    case 0x75: return m->pdr[0];
    case 0x77: return m->pdr[1];
    default: return 0;
    }
}

void smpc_write(saturn_t *s, uint32_t off, uint8_t v)
{
    smpc_t *m = &s->smpc;
    off &= 0x7F;
    if (off >= 0x01 && off <= 0x0D && (off & 1)) {
        int i = (int)(off >> 1);
        if (i == 0 && m->intback_pending_periph) {
            if (v & 0x40) {                               /* break */
                m->intback_pending_periph = 0;
                m->sr &= 0x0F;
            } else if ((v & 0x80) != (m->ireg[0] & 0x80)) {   /* continue */
                m->comreg = CMD_INTBACK;
                m->intback_phase = 1;
                m->busy_lines = 1;
            }
        }
        m->ireg[i] = v;
        return;
    }
    switch (off) {
    case 0x1F:
        m->comreg = v;
        if (s->verbose > 1 && v != CMD_INTBACK) fprintf(stderr, "SMPC command %02x pc=%08x\n", v, s->msh2.pc);
        m->intback_phase = 0;
        m->busy_lines = v == CMD_INTBACK ? 2 : 1;
        return;
    case 0x63: m->sf = v & 1; return;
    case 0x75: m->pdr[0] = v; return;
    case 0x77: m->pdr[1] = v; return;
    case 0x79: m->ddr[0] = v; return;
    case 0x7B: m->ddr[1] = v; return;
    case 0x7D: m->iosel = v; return;
    case 0x7F: m->exle = v; return;
    default: return;
    }
}
