// FireHearth recomp: VDP1 job semantics for the GPU, a line-for-line port of
// src/machine/vdp1_raster.c (the definition). Buffers hold the C structs as uploaded:
// v1_cmd_t is 15 words, v1_job_t 8 words; VRAM is raw bytes (Saturn big-endian data).

#define CMD_WORDS 15u
#define JOB_WORDS 8u

uint vram_byte(uint a) { a = (a & 0x7FFFFu) + VRAM_BASE; return (VRAM[a >> 2] >> ((a & 3u) * 8u)) & 0xFFu; }
uint vram16(uint a) {
    a = (a & 0x7FFFEu) + VRAM_BASE;
    uint w = VRAM[a >> 2];
    uint h = (a & 2u) != 0u ? (w >> 16) : (w & 0xFFFFu);
    return ((h & 0xFFu) << 8) | (h >> 8);
}

int sx16(uint w) { return int(w << 16) >> 16; }        // low half, signed
int sx16h(uint w) { return int(w) >> 16; }             // high half, signed

struct Cmd {
    uint textured, color_mode, ccalc, gouraud, hflip, vflip;
    uint cmd_mode, colr, srca, lut, w, h;
    int sys_clip_x, sys_clip_y, uclip_x0, uclip_y0, uclip_x1, uclip_y1;
};

Cmd load_cmd(uint idx) {
    uint b = (CMD_BASE + idx) * CMD_WORDS;
    Cmd c;
    uint w0 = CMDS[b], w1 = CMDS[b + 1u], w2 = CMDS[b + 2u], w5 = CMDS[b + 5u];
    c.textured = (w0 >> 8) & 0xFFu; c.color_mode = (w0 >> 16) & 0xFFu; c.ccalc = w0 >> 24;
    c.gouraud = w1 & 0xFFu; c.hflip = (w1 >> 8) & 0xFFu; c.vflip = (w1 >> 16) & 0xFFu;
    c.cmd_mode = w2 & 0xFFFFu; c.colr = w2 >> 16;
    c.srca = CMDS[b + 3u]; c.lut = CMDS[b + 4u];
    c.w = w5 & 0xFFFFu; c.h = w5 >> 16;
    c.sys_clip_x = sx16(CMDS[b + 12u]); c.sys_clip_y = sx16h(CMDS[b + 12u]);
    c.uclip_x0 = sx16(CMDS[b + 13u]); c.uclip_y0 = sx16h(CMDS[b + 13u]);
    c.uclip_x1 = sx16(CMDS[b + 14u]); c.uclip_y1 = sx16h(CMDS[b + 14u]);
    return c;
}

struct Job { int x0, y0, x1, y1; uint cmd, t; int unum; uint uplus, g0, g1; int tfx; };

Job load_job(uint idx) {
    uint b = idx * JOB_WORDS;
    Job j;
    j.x0 = int(JOBS[b]); j.y0 = int(JOBS[b + 1u]); j.x1 = int(JOBS[b + 2u]); j.y1 = int(JOBS[b + 3u]);
    j.cmd = JOBS[b + 4u] & 0xFFFFu; j.t = JOBS[b + 4u] >> 16;
    j.unum = sx16(JOBS[b + 5u]); j.uplus = JOBS[b + 5u] >> 16;
    j.g0 = JOBS[b + 6u] & 0xFFFFu; j.g1 = JOBS[b + 6u] >> 16;
    j.tfx = int(JOBS[b + 7u]);
    return j;
}

// C division truncates toward zero; make that explicit for negative numerators.
int tdiv(int a, int b) { return a >= 0 ? a / b : -((-a) / b); }

uint lerp_rgb(uint a, uint b, int num, int den) {
    if (den <= 0) return a;
    int ar = int(a & 31u), ag = int((a >> 5) & 31u), ab = int((a >> 10) & 31u);
    int r = ar + tdiv((int(b & 31u) - ar) * num, den);
    int g = ag + tdiv((int((b >> 5) & 31u) - ag) * num, den);
    int bl = ab + tdiv((int((b >> 10) & 31u) - ab) * num, den);
    return uint(bl) << 10 | uint(g) << 5 | uint(r);
}

uint gouraud_apply(uint c, uint g) {
    int r = clamp(int(c & 31u) + int(g & 31u) - 16, 0, 31);
    int gg = clamp(int((c >> 5) & 31u) + int((g >> 5) & 31u) - 16, 0, 31);
    int b = clamp(int((c >> 10) & 31u) + int((g >> 10) & 31u) - 16, 0, 31);
    return (c & 0x8000u) | uint(b) << 10 | uint(gg) << 5 | uint(r);
}

// Texel fetch: returns true and the colour, false if transparent; ends counts end codes.
bool texel(Cmd c, int u, int t, out uint col, inout int ends) {
    col = 0u;
    if (c.hflip != 0u) u = int(c.w) - 1 - u;
    if (c.vflip != 0u) t = int(c.h) - 1 - t;
    bool ecd = (c.cmd_mode & 0x80u) != 0u, spd = (c.cmd_mode & 0x40u) != 0u;
    uint base = c.srca;
    if (c.color_mode <= 1u) {
        uint b = vram_byte(base + uint(t * int(c.w) + u) / 2u);
        uint px = (u & 1) != 0 ? (b & 0xFu) : (b >> 4);
        if (!ecd && px == 0xFu) { ends++; return false; }
        if (!spd && px == 0u) return false;
        col = c.color_mode == 0u ? ((c.colr & 0xFFF0u) | px) : vram16(c.lut + px * 2u);
        return true;
    }
    if (c.color_mode <= 4u) {
        uint px = vram_byte(base + uint(t * int(c.w) + u));
        if (!ecd && px == 0xFFu) { ends++; return false; }
        if (!spd && px == 0u) return false;
        if (c.color_mode == 2u) col = (c.colr & 0xFFC0u) | (px & 0x3Fu);
        else if (c.color_mode == 3u) col = (c.colr & 0xFF80u) | (px & 0x7Fu);
        else col = (c.colr & 0xFF00u) | px;
        return true;
    }
    uint px = vram16(base + uint(t * int(c.w) + u) * 2u);
    if (!ecd && px == 0x7FFFu) { ends++; return false; }
    if (!spd && (px & 0x8000u) == 0u) return false;
    col = px;
    return true;
}

int job_u(Job j, int i, int n) {
    int den = n + int(j.uplus);
    return den != 0 ? tdiv(i * j.unum, den) : 0;
}
