#include "staticcache.hpp"
#include "world.hpp"
#include "isoview.hpp"
#include "atlas.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

// ---------------------------------------------------------------------------
// 4×4 matrix multiply (copy of rlMatrixMultiply from rlgl.h, which is static
// and not linkable from user code).
// ---------------------------------------------------------------------------
static Matrix mat_mul(const Matrix &a, const Matrix &b) {
    // Copy of rlMatrixMultiply from rlgl.h (row-major, 16 floats m0..m15).
    Matrix r;
    r.m0  = a.m0 *b.m0  + a.m1 *b.m4  + a.m2 *b.m8  + a.m3 *b.m12;
    r.m1  = a.m0 *b.m1  + a.m1 *b.m5  + a.m2 *b.m9  + a.m3 *b.m13;
    r.m2  = a.m0 *b.m2  + a.m1 *b.m6  + a.m2 *b.m10 + a.m3 *b.m14;
    r.m3  = a.m0 *b.m3  + a.m1 *b.m7  + a.m2 *b.m11 + a.m3 *b.m15;
    r.m4  = a.m4 *b.m0  + a.m5 *b.m4  + a.m6 *b.m8  + a.m7 *b.m12;
    r.m5  = a.m4 *b.m1  + a.m5 *b.m5  + a.m6 *b.m9  + a.m7 *b.m13;
    r.m6  = a.m4 *b.m2  + a.m5 *b.m6  + a.m6 *b.m10 + a.m7 *b.m14;
    r.m7  = a.m4 *b.m3  + a.m5 *b.m7  + a.m6 *b.m11 + a.m7 *b.m15;
    r.m8  = a.m8 *b.m0  + a.m9 *b.m4  + a.m10*b.m8  + a.m11*b.m12;
    r.m9  = a.m8 *b.m1  + a.m9 *b.m5  + a.m10*b.m9  + a.m11*b.m13;
    r.m10 = a.m8 *b.m2  + a.m9 *b.m6  + a.m10*b.m10 + a.m11*b.m14;
    r.m11 = a.m8 *b.m3  + a.m9 *b.m7  + a.m10*b.m11 + a.m11*b.m15;
    r.m12 = a.m12*b.m0  + a.m13*b.m4  + a.m14*b.m8  + a.m15*b.m12;
    r.m13 = a.m12*b.m1  + a.m13*b.m5  + a.m14*b.m9  + a.m15*b.m13;
    r.m14 = a.m12*b.m2  + a.m13*b.m6  + a.m14*b.m10 + a.m15*b.m14;
    r.m15 = a.m12*b.m3  + a.m13*b.m7  + a.m14*b.m11 + a.m15*b.m15;
    return r;
}

// ---------------------------------------------------------------------------
// MergedTexture
// ---------------------------------------------------------------------------
MergedTexture MergedTexture::build(const std::vector<const Atlas *> &atlases) {
    MergedTexture result;
    if (atlases.empty()) return result;

    int n = std::min((int)atlases.size(), 8);
    int max_h = 0, total_w = 0;
    for (int i = 0; i < n; ++i) {
        result.offset_x[i] = total_w;
        total_w += atlases[i]->atlas_width();
        max_h = std::max(max_h, atlases[i]->atlas_height());
    }
    result.merged_width = total_w;
    result.merged_height = max_h;
    result.count = n;

    Image merged = GenImageColor(total_w, max_h, BLANK);
    for (int i = 0; i < n; ++i) {
        Image img = LoadImageFromTexture(atlases[i]->texture());
        ImageFormat(&img, PIXELFORMAT_UNCOMPRESSED_R8G8B8A8);
        // Exact byte copy, not ImageDrawImage: drawing alpha-blends the
        // source onto the blank canvas, which shifts semi-transparent
        // alpha by +1 (e.g. 128 -> 129) and makes static holograms
        // render slightly more solid than the batch path (TODO 3.6a).
        unsigned char *dst = (unsigned char *)merged.data + (size_t)result.offset_x[i] * 4;
        const unsigned char *src = (const unsigned char *)img.data;
        for (int row = 0; row < img.height; ++row) {
            memcpy(dst, src, (size_t)img.width * 4);
            dst += (size_t)total_w * 4;
            src += (size_t)img.width * 4;
        }
        UnloadImage(img);
    }
    result.tex = LoadTextureFromImage(merged);
    UnloadImage(merged);
    return result;
}

// ---------------------------------------------------------------------------
// StaticTileCache
// ---------------------------------------------------------------------------
StaticTileCache::StaticTileCache() = default;

StaticTileCache::~StaticTileCache() {
    if (vao_) rlUnloadVertexArray(vao_);
    if (vbo_) rlUnloadVertexBuffer(vbo_);
}

void StaticTileCache::ensure_gl() {
    if (gl_ready_) return;
    vao_ = rlLoadVertexArray();
    gl_ready_ = true;
}

void StaticTileCache::bind_attributes() {
    rlEnableVertexArray(vao_);
    rlSetVertexAttribute(0, 2, 0x1406 /*RL_FLOAT*/, false, 20, 0);
    rlSetVertexAttribute(1, 2, 0x1406, false, 20, 8);
    rlSetVertexAttribute(3, 4, 0x1401 /*RL_UNSIGNED_BYTE*/, true, 20, 16);
    // rlSetVertexAttribute only calls glVertexAttribPointer; the attribute
    // arrays must be enabled explicitly or every vertex reads the default
    // (0,0,0,1) and the whole batch collapses to a point.
    rlEnableVertexAttribute(0);
    rlEnableVertexAttribute(1);
    rlEnableVertexAttribute(3);
    rlDisableVertexArray();
}

void StaticTileCache::upload() {
    if (!gl_ready_) return;
    const int n = (int)vertices_.size();
    if (n == 0) {
        // No non-empty cells: nothing to upload (and rlUpdateVertexBuffer on a
        // missing/empty VBO would raise a GL error).
        if (vbo_) { rlUnloadVertexBuffer(vbo_); vbo_ = 0; vbo_count_ = 0; }
        valid_lo_ = 0;
        valid_hi_ = 0;
        return;
    }
    if (n != vbo_count_) {
        // Vertex count changed (e.g. a transition finished and added tiles):
        // reallocate the VBO — glBufferSubData cannot grow the buffer — and
        // re-point the VAO at the new buffer object.
        if (vbo_) rlUnloadVertexBuffer(vbo_);
        vbo_ = rlLoadVertexBuffer(vertices_.data(), n * (int)sizeof(CacheVertex), true);
        vbo_count_ = n;
        bind_attributes();
        valid_lo_ = 0;
        valid_hi_ = n;
        return;
    }
    // For the draft: upload the entire VBO every time.
    rlUpdateVertexBuffer(vbo_, vertices_.data(), n * (int)sizeof(CacheVertex), 0);
    valid_lo_ = 0;
    valid_hi_ = n;
}

void StaticTileCache::rebuild(const World &world, const IsometricView &iso, const MergedTexture &merged) {
    width_ = (int)world.width();
    height_ = (int)world.height();
    // Vacated cells must lose their old offsets before the VBO is repacked.
    cells_.assign((size_t)width_ * height_, CacheCellRec{});
    vertices_.clear();

    tex_id_ = merged.tex.id;

    const int n_atlases = (int)iso.atlas_count();
    (void)n_atlases;

    // Emit all non-empty cells in painter's order: ascending (x+y), then ascending x.
    for (int sum = 0; sum <= width_ + height_ - 2; ++sum) {
        int x_lo = std::max(0, sum - height_ + 1);
        int x_hi = std::min(width_ - 1, sum);
        for (int x = x_lo; x <= x_hi; ++x) {
            int y = sum - x;
            int ci = y * width_ + x;
            const WorldElement &elem = world.get_ref((usize)x, (usize)y);
            if (elem.empty()) continue;

            int base_off = (int)vertices_.size();
            float up_count = 0.0f;

            // Mirror draw_tile_stack's elevation accounting EXACTLY: up_count
            // is bumped for every non-END tier — including SKIP placeholders,
            // which occupy a level without drawing — or later elevated tiers
            // render one level too low (e.g. a tall box: base + SKIP + tip).
            for (int i = 0; i < 8 && elem.stacked_tiles[i] != WorldElement::END; ++i) {
                const bool elevated = !(elem.is_walkable(i) || elem.is_player(i) || elem.has_floor_overlay());
                if (elem.stacked_tiles[i] != WorldElement::SKIP) {
                    float gx = (float)x - (elevated ? up_count : 0.0f);
                    float gy = (float)y - (elevated ? up_count : 0.0f);

                    emit_quad(elem.atlas(i), elem.stacked_tiles[i] + elem.anim_step[i],
                              gx, gy, elem.tint(i), iso, merged);
                }
                up_count += elevated ? 1.0f : 0.0f;
            }

            int cnt = (int)vertices_.size() - base_off;
            if (cnt > 0)
                cells_[ci] = CacheCellRec{ base_off, cnt };
        }
    }
}

void StaticTileCache::emit_quad(usize atlas_idx, usize sprite_idx,
                                 float gx, float gy, Color tint,
                                 const IsometricView &iso, const MergedTexture &merged) {
    const Atlas &atlas = iso.atlas_ref(atlas_idx);
    const f32_4 rect = atlas.sprite_rect(sprite_idx);
    const f32_2 tsize = atlas.tile_size();
    const f32 tscale = iso.tile_scale(atlas_idx);

    // Top-left screen position (without camera).
    f32_2 iso_pos = iso.sprite_origin(gx, gy, atlas_idx);
    float px = std::round(iso_pos.x);
    float py = std::round(iso_pos.y);
    float sx = std::round(tsize.x * tscale);
    float sy = std::round(tsize.y * tscale);

    // Merged-texture UVs.
    int ox = merged.offset_x[atlas_idx];
    float mw = (float)merged.merged_width;
    float mh = (float)merged.merged_height;
    float u0 = (float)(ox + (int)rect.x) / mw;
    float v0 = (float)(int)rect.y / mh;
    float u1 = (float)(ox + (int)(rect.x + rect.width)) / mw;
    float v1 = (float)(int)(rect.y + rect.height) / mh;

    // Two CCW triangles (triangle list — rlDrawVertexArray uses GL_TRIANGLES,
    // so a 4-vertex quad would lose its last vertex): TL BL BR, TL BR TR.
    vertices_.push_back({ px, py,     u0, v0, tint.r, tint.g, tint.b, tint.a });
    vertices_.push_back({ px, py + sy, u0, v1, tint.r, tint.g, tint.b, tint.a });
    vertices_.push_back({ px + sx, py + sy, u1, v1, tint.r, tint.g, tint.b, tint.a });
    vertices_.push_back({ px, py,     u0, v0, tint.r, tint.g, tint.b, tint.a });
    vertices_.push_back({ px + sx, py + sy, u1, v1, tint.r, tint.g, tint.b, tint.a });
    vertices_.push_back({ px + sx, py, u1, v0, tint.r, tint.g, tint.b, tint.a });
}

void StaticTileCache::frame_begin(const World &world, const IsometricView &iso, const MergedTexture &merged) {
    camera_ = iso.get_position();
    ensure_gl();

    // Zoom has no explicit hook: detect a tile-scale change via a cheap
    // signature and invalidate (a rebuild re-emits all vertices at the new
    // scale; UVs are unaffected).
    unsigned sig = 0;
    for (usize a = 0; a < iso.atlas_count(); ++a)
        sig = sig * 1000003u + (unsigned)std::lround(iso.tile_scale(a) * 1000.0f);
    if (sig != scale_sig_) {
        built_ = false;
        uploaded_ = false;
        scale_sig_ = sig;
    }

    if (!built_) {
        rebuild(world, iso, merged);
        built_ = true;
        uploaded_ = false;
    }
    if (!uploaded_) {
        upload();
        uploaded_ = true;
    }
}

void StaticTileCache::note_anim_step() {
    // Draft: mark the whole cache dirty (full rebuild + re-upload next frame).
    // A future optimization would re-emit only the animated tiers in place.
    built_ = false;
    uploaded_ = false;
}

void StaticTileCache::begin_raw_draw() {
    // Flush any pending raylib batch draw calls (ClearBackground, or
    // transition tiles interleaved before this point). The batch draw leaves
    // the shader, VAO and texture unbound, so set up the raw-GL state below.
    rlDrawRenderBatchActive();

    // Compute MVP = T(camera) * modelview * projection.
    Matrix proj = rlGetMatrixProjection();
    Matrix mv = rlGetMatrixModelview();
    Matrix mvp_dyn = mat_mul(mv, proj);
    Matrix T = { 1,0,0,0, 0,1,0,0, 0,0,1,0, 0,0,0,1 };
    T.m12 = camera_.x;
    T.m13 = camera_.y;
    Matrix mvp_raw = mat_mul(T, mvp_dyn);

    // The batch flush unbound the shader program, so re-enable the default
    // one before setting uniforms (glUniform* only affects the active program).
    // Note: RL_SHADER_LOC_MATRIX_MVP is an index into the locations array;
    // the GL uniform location is rlGetShaderLocsDefault()[that index].
    rlEnableShader(rlGetShaderIdDefault());
    // The first static draw can precede any raylib batch setting the tint.
    const float white[] = {1, 1, 1, 1};
    rlSetUniform(rlGetShaderLocsDefault()[SHADER_LOC_COLOR_DIFFUSE], white, SHADER_UNIFORM_VEC4, 1);
    rlSetUniformMatrix(rlGetShaderLocsDefault()[6 /* RL_SHADER_LOC_MATRIX_MVP */], mvp_raw);
    rlEnableTexture(tex_id_);
    rlEnableVertexArray(vao_);
}

void StaticTileCache::end_raw_draw() {
    rlDisableVertexArray();
    rlDisableShader();
    rlDisableTexture();
}

void StaticTileCache::draw_segment(int offset, int count) const {
    if (offset < 0 || count <= 0) return;
    rlDrawVertexArray(offset, count);
}

bool StaticTileCache::has_cell(usize x, usize y) const {
    if (x >= (usize)width_ || y >= (usize)height_) return false;
    return cells_[y * (usize)width_ + x].offset >= 0;
}

CacheCellRec StaticTileCache::cell_rec(usize x, usize y) const {
    if (x >= (usize)width_ || y >= (usize)height_) return {};
    return cells_[y * (usize)width_ + x];
}
