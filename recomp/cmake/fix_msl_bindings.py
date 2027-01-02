#!/usr/bin/env python3
"""Remap SPIRV-Cross generated Metal [[buffer(N)]], [[texture(N)]], and [[sampler(N)]] slots
on `kernel void main0(...)` to match SDL3 SDL_GPU's exact Metal compute layout:
  [[buffer]]:  uniform buffers (set=2), then RO storage buffers (set=0), then RW storage buffers (set=1)
  [[texture]]: sampled textures (set=0), then RO storage textures (set=0), then RW storage textures (set=1)
  [[sampler]]: sampled textures' samplers (set=0)
"""
import re
import sys


def parse_glsl_bindings(glsl_src: str):
    ubos = []     # (binding, block_name)
    ro_bufs = []  # (binding, block_name)
    rw_bufs = []  # (binding, block_name)
    samplers = [] # (binding, var_name)
    ro_texs = []  # (binding, var_name)
    rw_texs = []  # (binding, var_name)

    # Storage / uniform buffers
    buf_re = re.compile(
        r"layout\s*\([^)]*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)[^)]*\)\s*"
        r"(readonly\s+|writeonly\s+)?(uniform|buffer)\s+(\w+)\s*\{"
    )
    for m in buf_re.finditer(glsl_src):
        s, b = int(m.group(1)), int(m.group(2))
        kind, name = m.group(4), m.group(5)
        if s == 2 and kind == "uniform":
            ubos.append((b, name))
        elif s == 0 and kind == "buffer":
            ro_bufs.append((b, name))
        elif s == 1 and kind == "buffer":
            rw_bufs.append((b, name))

    # Sampled textures (sampler2D)
    samp_re = re.compile(
        r"layout\s*\([^)]*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)[^)]*\)\s*"
        r"uniform\s+sampler2D\s+(\w+)\s*;"
    )
    for m in samp_re.finditer(glsl_src):
        s, b, name = int(m.group(1)), int(m.group(2)), m.group(3)
        if s == 0:
            samplers.append((b, name))

    # Storage images (image2D)
    img_re = re.compile(
        r"layout\s*\([^)]*set\s*=\s*(\d+)\s*,\s*binding\s*=\s*(\d+)[^)]*\)\s*"
        r"uniform\s+(?:readonly\s+|writeonly\s+|coherent\s+)*image2D\s+(\w+)\s*;"
    )
    for m in img_re.finditer(glsl_src):
        s, b, name = int(m.group(1)), int(m.group(2)), m.group(3)
        if s == 0:
            ro_texs.append((b, name))
        elif s == 1:
            rw_texs.append((b, name))

    ubos.sort()
    ro_bufs.sort()
    rw_bufs.sort()
    samplers.sort()
    ro_texs.sort()
    rw_texs.sort()

    buf_map = {}
    slot = 0
    for _, name in ubos:
        buf_map[name] = slot
        slot += 1
    for _, name in ro_bufs:
        buf_map[name] = slot
        slot += 1
    for _, name in rw_bufs:
        buf_map[name] = slot
        slot += 1

    tex_map = {}
    samp_map = {}
    tslot = 0
    sslot = 0
    for _, name in samplers:
        tex_map[name] = tslot
        samp_map[f"{name}Smplr"] = sslot
        tslot += 1
        sslot += 1
    for _, name in ro_texs:
        tex_map[name] = tslot
        tslot += 1
    for _, name in rw_texs:
        tex_map[name] = tslot
        tslot += 1

    return buf_map, tex_map, samp_map


def rewrite_metal(metal_src: str, buf_map: dict, tex_map: dict, samp_map: dict) -> str:
    m = re.search(r"(kernel\s+void\s+main0\s*\()(.*?)(\)\s*\{)", metal_src, re.DOTALL)
    if not m:
        return metal_src
    params = m.group(2)

    def repl_buf(pm):
        prefix, block_name, middle = pm.group(1), pm.group(2), pm.group(3)
        if block_name in buf_map:
            return f"{prefix}{block_name}{middle}[[buffer({buf_map[block_name]})]]"
        return pm.group(0)

    def repl_tex(pm):
        prefix, var_name, middle = pm.group(1), pm.group(2), pm.group(3)
        if var_name in tex_map:
            return f"{prefix}{var_name}{middle}[[texture({tex_map[var_name]})]]"
        return pm.group(0)

    def repl_samp(pm):
        prefix, var_name, middle = pm.group(1), pm.group(2), pm.group(3)
        if var_name in samp_map:
            return f"{prefix}{var_name}{middle}[[sampler({samp_map[var_name]})]]"
        return pm.group(0)

    params = re.sub(
        r"((?:constant|const\s+device|device)\s+)(\w+)(&\s+\w+\s+)\[\[buffer\(\d+\)\]\]",
        repl_buf,
        params,
    )
    params = re.sub(
        r"(texture2d<[^>]+>\s+)(\w+)(\s+)\[\[texture\(\d+\)\]\]",
        repl_tex,
        params,
    )
    params = re.sub(
        r"(sampler\s+)(\w+)(\s+)\[\[sampler\(\d+\)\]\]",
        repl_samp,
        params,
    )
    return metal_src[:m.start()] + m.group(1) + params + m.group(3) + metal_src[m.end():]


def main():
    if len(sys.argv) != 3:
        sys.exit("usage: fix_msl_bindings.py <shader.comp> <shader.metal>")
    glsl_path, metal_path = sys.argv[1], sys.argv[2]
    with open(glsl_path, "r", encoding="utf-8") as f:
        glsl_src = f.read()
    with open(metal_path, "r", encoding="utf-8") as f:
        metal_src = f.read()
    buf_map, tex_map, samp_map = parse_glsl_bindings(glsl_src)
    out = rewrite_metal(metal_src, buf_map, tex_map, samp_map)
    with open(metal_path, "w", encoding="utf-8") as f:
        f.write(out)


if __name__ == "__main__":
    main()
