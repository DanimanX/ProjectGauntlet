#include "reframe_scene.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace {

inline void rgb555_to_f3(uint16_t c, float& r, float& g, float& b) {
    r = (float)(c & 31u) * (1.0f / 31.0f);
    g = (float)((c >> 5) & 31u) * (1.0f / 31.0f);
    b = (float)((c >> 10) & 31u) * (1.0f / 31.0f);
}

inline float rgb555_luma(uint16_t c) {
    float r, g, b;
    rgb555_to_f3(c, r, g, b);
    return 0.2126f * r + 0.7152f * g + 0.0722f * b;
}

inline void normalize3(float& x, float& y, float& z) {
    const float len = std::sqrt(x * x + y * y + z * z);
    if (len > 1e-5f) { x /= len; y /= len; z /= len; }
    else { x = 0.0f; y = 0.0f; z = 1.0f; }
}

} // namespace

void ReFrameScene::extract(const video_log_t* log, int screen_w, int screen_h,
                           TexPack* tex_pack, bool auto_pbr, const RfTelemetryHints& hints) {
    prims_.clear();
    lights_.clear();
    grid_cells_.assign((size_t)kGridW * kGridH * 2u, 0u);
    grid_indices_.clear();

    if (!log || screen_w <= 0 || screen_h <= 0) return;

    // Stage-aware lighting atmosphere (Thunder Force V stages)
    if (!hints.valid) {
        // Title screen, menus, cutscenes: deep-space contrast with crisp metallic key light
        sun_dir[0] = 0.45f; sun_dir[1] = -0.45f; sun_dir[2] = 0.77f;
        sun_color[0] = 1.05f; sun_color[1] = 1.00f; sun_color[2] = 1.08f;
        sky_color[0] = 0.14f; sky_color[1] = 0.18f; sky_color[2] = 0.28f;
        ground_color[0] = 0.08f; ground_color[1] = 0.10f; ground_color[2] = 0.16f;
    } else if (hints.boss_phase) {
        sun_dir[0] = 0.35f; sun_dir[1] = -0.45f; sun_dir[2] = 0.82f;
        sun_color[0] = 1.15f; sun_color[1] = 0.82f; sun_color[2] = 0.72f;
        sky_color[0] = 0.24f; sky_color[1] = 0.10f; sky_color[2] = 0.22f;
        ground_color[0] = 0.16f; ground_color[1] = 0.06f; ground_color[2] = 0.10f;
    } else if (hints.stage == 2) {
        // Wood / industrial twilight
        sun_dir[0] = -0.45f; sun_dir[1] = -0.50f; sun_dir[2] = 0.74f;
        sun_color[0] = 1.08f; sun_color[1] = 0.88f; sun_color[2] = 0.68f;
        sky_color[0] = 0.16f; sky_color[1] = 0.20f; sky_color[2] = 0.32f;
        ground_color[0] = 0.10f; ground_color[1] = 0.11f; ground_color[2] = 0.14f;
    } else if (hints.stage >= 5) {
        // Deep orbital / space fortress
        sun_dir[0] = 0.55f; sun_dir[1] = -0.35f; sun_dir[2] = 0.75f;
        sun_color[0] = 0.90f; sun_color[1] = 0.96f; sun_color[2] = 1.15f;
        sky_color[0] = 0.08f; sky_color[1] = 0.14f; sky_color[2] = 0.30f;
        ground_color[0] = 0.05f; ground_color[1] = 0.08f; ground_color[2] = 0.16f;
    } else {
        // Stage 1 "No Blue" / default: crisp orbital sunlight over ocean & cloud layer
        sun_dir[0] = 0.46f; sun_dir[1] = -0.52f; sun_dir[2] = 0.72f;
        sun_color[0] = 1.05f; sun_color[1] = 0.97f; sun_color[2] = 0.90f;
        sky_color[0] = 0.14f; sky_color[1] = 0.26f; sky_color[2] = 0.48f;
        ground_color[0] = 0.08f; ground_color[1] = 0.16f; ground_color[2] = 0.30f;
    }
    normalize3(sun_dir[0], sun_dir[1], sun_dir[2]);

    // Find the last VE_COMPOSE for VDP2 CRAM / display_fb and the last VE_DRAW matching it.
    int last_compose = -1;
    for (int e = 0; e < log->nev; e++) {
        if (log->ev[e].type == VE_COMPOSE) last_compose = e;
    }
    const vlog_v2_t* v2 = last_compose >= 0 ? &log->v2[log->ev[last_compose].snap] : nullptr;
    const uint8_t* cram = v2 ? v2->cram : nullptr;
    const uint16_t cram_mode = v2 ? (uint16_t)((v2->regs[0][0x0E >> 1] >> 12) & 3u) : 0u;
    const int disp_fb = v2 ? (v2->display_fb & 1) : -1;

    // Locate the most recent VE_DRAW for the displayed framebuffer (or any VE_DRAW if none).
    int draw_ev = -1;
    for (int e = log->nev - 1; e >= 0; e--) {
        if (log->ev[e].type == VE_DRAW) {
            if (disp_fb < 0 || (log->ev[e].fb & 1) == disp_fb) {
                draw_ev = e;
                break;
            }
            if (draw_ev < 0) draw_ev = e;
        }
    }

    if (tex_pack) tex_pack->begin_frame();
    const float inv_w = 1.0f / (float)screen_w;
    const float inv_h = 1.0f / (float)screen_h;

    if (draw_ev >= 0) {
        const vlog_event_t& ev = log->ev[draw_ev];
        const uint8_t* vram = (ev.snap >= 0 && ev.snap < log->nvram) ? log->vram[ev.snap] : nullptr;
        const uint32_t total_cmds = ev.count;
        prims_.reserve(std::min<size_t>(total_cmds, kMaxPrims));

        for (uint32_t c = 0; c < total_cmds && (int)prims_.size() < kMaxPrims; c++) {
            const v1_cmd_t& cmd = log->cmd[ev.first + c];
            if (cmd.kind == V1K_LINE) continue;

            float x[4], y[4];
            if (cmd.kind == V1K_RECT) {
                const float rx = (float)cmd.x[0];
                const float ry = (float)cmd.y[0];
                const float rw = (float)cmd.x[1];
                const float rh = (float)cmd.y[1];
                if (rw <= 0.0f || rh <= 0.0f || rw > 1024.0f || rh > 512.0f) continue;
                x[0] = rx;      y[0] = ry;
                x[1] = rx + rw; y[1] = ry;
                x[2] = rx + rw; y[2] = ry + rh;
                x[3] = rx;      y[3] = ry + rh;
            } else {
                for (int i = 0; i < 4; i++) {
                    x[i] = (float)cmd.x[i];
                    y[i] = (float)cmd.y[i];
                }
            }

            // Compute normalized screen bounding box and cull off-screen / degenerate / full-screen clear quads
            float minx = std::min({x[0], x[1], x[2], x[3]}) * inv_w;
            float maxx = std::max({x[0], x[1], x[2], x[3]}) * inv_w;
            float miny = std::min({y[0], y[1], y[2], y[3]}) * inv_h;
            float maxy = std::max({y[0], y[1], y[2], y[3]}) * inv_h;
            if (maxx <= 0.0f || minx >= 1.0f || maxy <= 0.0f || miny >= 1.0f) continue;
            const float bw = maxx - minx, bh = maxy - miny;
            if (bw < 1e-4f || bh < 1e-4f) continue;
            // Skip full-screen / wide-banner untextured or title fade quads so they don't cast fake sky shadows
            if (!cmd.textured && !cmd.gouraud && bw > 0.65f) continue;
            if (cmd.kind == V1K_RECT && bw > 0.72f && bh < 0.24f) continue;

            // Resolve PBR material & optional HD PBR atlas texture
            PbrMaterial mat;
            uint64_t hash = 0;
            const TexEntry* entry = nullptr;
            if (tex_pack && cmd.textured && vram) {
                tex_pack->auto_pbr = auto_pbr;
                entry = tex_pack->resolve_vdp1(cmd, vram, cram, cram_mode, hints.stage, true, mat, hash);
            } else if (auto_pbr) {
                mat = TexPack::classify_vdp1_material(cmd, nullptr, 0, 0);
            }

            RfPrim p{};
            p.v0x = x[0] * inv_w; p.v0y = y[0] * inv_h;
            p.v1x = x[1] * inv_w; p.v1y = y[1] * inv_h;
            p.v2x = x[2] * inv_w; p.v2y = y[2] * inv_h;
            p.v3x = x[3] * inv_w; p.v3y = y[3] * inv_h;

            // Painter's order Z reconstruction: Saturn draws back-to-front.
            // Earlier commands are further (higher Z ~ 0.85), later commands are nearer (lower Z ~ 0.12).
            const float order_t = total_cmds > 1 ? (float)c / (float)(total_cmds - 1) : 0.5f;
            p.z_depth = 0.85f - order_t * 0.72f;
            p.thickness = (cmd.kind == V1K_QUAD) ? 0.055f : 0.025f;

            // Reconstruct 3D surface normal from Gouraud shading gradient or quad perspective taper
            float nx = 0.0f, ny = 0.0f, nz = 1.0f;
            if (cmd.gouraud) {
                const float g0 = rgb555_luma(cmd.grd[0]);
                const float g1 = rgb555_luma(cmd.grd[1]);
                const float g2 = rgb555_luma(cmd.grd[2]);
                const float g3 = rgb555_luma(cmd.grd[3]);
                nx = ((g1 + g2) - (g0 + g3)) * 1.6f;
                ny = ((g2 + g3) - (g0 + g1)) * 1.6f;
                nz = 0.85f;
            } else if (cmd.kind == V1K_QUAD) {
                const float top_w = std::hypot(p.v1x - p.v0x, p.v1y - p.v0y);
                const float bot_w = std::hypot(p.v2x - p.v3x, p.v2y - p.v3y);
                const float lft_h = std::hypot(p.v3x - p.v0x, p.v3y - p.v0y);
                const float rgt_h = std::hypot(p.v2x - p.v1x, p.v2y - p.v1y);
                const float avg_w = std::max(0.01f, 0.5f * (top_w + bot_w));
                const float avg_h = std::max(0.01f, 0.5f * (lft_h + rgt_h));
                nx = std::clamp((rgt_h - lft_h) / avg_h, -0.65f, 0.65f);
                ny = std::clamp((bot_w - top_w) / avg_w, -0.65f, 0.65f);
                nz = 0.90f;
            }
            normalize3(nx, ny, nz);
            p.nx = nx; p.ny = ny; p.nz = nz;

            p.roughness = mat.roughness;
            p.metallic = mat.metallic;
            p.emissive = mat.emissive_strength;

            // Representative color (from Gouraud average, flat colr, or emissive color)
            if (!cmd.textured) {
                rgb555_to_f3(cmd.colr, p.color_r, p.color_g, p.color_b);
            } else if (mat.emissive_strength > 0.5f) {
                p.color_r = mat.emissive_r;
                p.color_g = mat.emissive_g;
                p.color_b = mat.emissive_b;
            } else {
                p.color_r = 0.85f; p.color_g = 0.88f; p.color_b = 0.92f;
            }

            uint32_t flags = RF_FLAG_NONE;
            if (cmd.kind == V1K_QUAD) flags |= RF_FLAG_QUAD_3D;
            if (!cmd.textured) flags |= RF_FLAG_FLAT_POLY;
            if ((cmd.ccalc & 3u) == 3u) flags |= RF_FLAG_HALF_TRANS;
            if (mat.emissive_strength >= 0.8f || mat.surface == RF_SURF_ENERGY || mat.surface == RF_SURF_EXPLOSION)
                flags |= RF_FLAG_EMISSIVE;

            // Detect HUD / UI elements (Thunder Force V top bar + top-left weapon hexes)
            const bool is_hud_strip = (cmd.kind == V1K_RECT) &&
                                      ((miny < 0.14f && bh < 0.13f) || (maxx < 0.27f && maxy < 0.34f) || (miny > 0.89f && bh < 0.10f)) &&
                                      !(flags & RF_FLAG_HALF_TRANS);
            if (is_hud_strip || mat.surface == RF_SURF_UI) {
                flags |= RF_FLAG_UI;
                p.z_depth = 0.02f;
            }

            if (entry && entry->atlas_w > 0 && entry->atlas_h > 0 && tex_pack) {
                flags |= RF_FLAG_HAS_ATLAS;
                const float inv_atlas = 1.0f / (float)tex_pack->atlas().dim;
                float u0 = (float)entry->atlas_x * inv_atlas;
                float v0 = (float)entry->atlas_y * inv_atlas;
                float du = (float)entry->atlas_w * inv_atlas;
                float dv = (float)entry->atlas_h * inv_atlas;
                // Honor Saturn VDP1 hflip / vflip so replaced HD textures match sprite facing!
                if (cmd.hflip) { u0 += du; du = -du; }
                if (cmd.vflip) { v0 += dv; dv = -dv; }
                p.atlas_u0 = u0;
                p.atlas_v0 = v0;
                p.atlas_du = du;
                p.atlas_dv = dv;
            }
            p.flags = flags;
            prims_.push_back(p);

            // Extract dynamic point light from bright emissive primitives (lasers, explosions, thrusters)
            if ((flags & RF_FLAG_EMISSIVE) && !(flags & RF_FLAG_UI) && (int)lights_.size() < kMaxLights) {
                const float cx = 0.5f * (minx + maxx);
                const float cy = 0.5f * (miny + maxy);
                const float radius = std::clamp(std::max(bw, bh) * 2.8f + 0.14f, 0.14f, 0.55f);
                const float intensity = std::clamp(mat.emissive_strength * 0.55f, 0.4f, 2.8f);

                // Merge with an existing nearby light to keep the light list compact and coherent
                bool merged = false;
                for (RfLight& L : lights_) {
                    const float d2 = (L.x - cx) * (L.x - cx) + (L.y - cy) * (L.y - cy);
                    if (d2 < 0.0045f) {
                        const float w = intensity / (L.intensity + intensity + 1e-4f);
                        L.x = L.x * (1.0f - w) + cx * w;
                        L.y = L.y * (1.0f - w) + cy * w;
                        L.z = std::min(L.z, std::max(0.04f, p.z_depth - 0.03f));
                        L.r = std::max(L.r, p.color_r);
                        L.g = std::max(L.g, p.color_g);
                        L.b = std::max(L.b, p.color_b);
                        L.radius = std::max(L.radius, radius);
                        L.intensity = std::min(3.5f, L.intensity + intensity * 0.35f);
                        merged = true;
                        break;
                    }
                }
                if (!merged) {
                    RfLight L{};
                    L.x = cx;
                    L.y = cy;
                    L.z = std::max(0.04f, p.z_depth - 0.03f);
                    L.radius = radius;
                    L.r = p.color_r;
                    L.g = p.color_g;
                    L.b = p.color_b;
                    L.intensity = intensity;
                    lights_.push_back(L);
                }
            }
        }
    }

    // Add telemetry-driven accent lights (Over Weapon surge, Boss alert, hit flash)
    if (hints.overweapon_active && (int)lights_.size() < kMaxLights) {
        lights_.push_back({0.32f, 0.50f, 0.18f, 0.55f, 1.0f, 0.82f, 0.35f, 1.1f + 0.8f * hints.overweapon_energy});
    }
    if (hints.boss_phase && (int)lights_.size() < kMaxLights) {
        lights_.push_back({0.78f, 0.48f, 0.22f, 0.65f, 1.0f, 0.25f, 0.38f, 1.15f});
    }
    if (hints.hit_flare > 0.15f && (int)lights_.size() < kMaxLights) {
        lights_.push_back({0.28f, 0.50f, 0.12f, 0.60f, 1.0f, 0.18f, 0.12f, 1.6f * hints.hit_flare});
    }

    // Build 32x24 spatial acceleration grid. Iterate prims in reverse order (front-to-back!)
    // so the nearest primitives come first in each tile cell for fast early-out intersection.
    const size_t ncells = (size_t)kGridW * kGridH;
    cell_counts_.assign(ncells, 0u);
    const int nprims = (int)prims_.size();

    auto prim_tile_box = [&](const RfPrim& p, int& x0, int& y0, int& x1, int& y1) {
        const float mn_x = std::min({p.v0x, p.v1x, p.v2x, p.v3x});
        const float mx_x = std::max({p.v0x, p.v1x, p.v2x, p.v3x});
        const float mn_y = std::min({p.v0y, p.v1y, p.v2y, p.v3y});
        const float mx_y = std::max({p.v0y, p.v1y, p.v2y, p.v3y});
        x0 = std::clamp((int)std::floor(mn_x * kGridW), 0, kGridW - 1);
        x1 = std::clamp((int)std::floor(mx_x * kGridW), 0, kGridW - 1);
        y0 = std::clamp((int)std::floor(mn_y * kGridH), 0, kGridH - 1);
        y1 = std::clamp((int)std::floor(mx_y * kGridH), 0, kGridH - 1);
    };

    for (int i = nprims - 1; i >= 0; i--) {
        int x0, y0, x1, y1;
        prim_tile_box(prims_[i], x0, y0, x1, y1);
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++)
                cell_counts_[(size_t)ty * kGridW + tx]++;
    }

    uint32_t total = 0;
    for (size_t c = 0; c < ncells; c++) {
        grid_cells_[c * 2u] = total;
        grid_cells_[c * 2u + 1u] = cell_counts_[c];
        cell_counts_[c] = total;
        total += grid_cells_[c * 2u + 1u];
    }

    grid_indices_.resize(total);
    for (int i = nprims - 1; i >= 0; i--) {
        int x0, y0, x1, y1;
        prim_tile_box(prims_[i], x0, y0, x1, y1);
        for (int ty = y0; ty <= y1; ty++)
            for (int tx = x0; tx <= x1; tx++)
                grid_indices_[cell_counts_[(size_t)ty * kGridW + tx]++] = (uint32_t)i;
    }
}
