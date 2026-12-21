#ifndef STATICCACHE_HPP_
#define STATICCACHE_HPP_

#include <cstddef>
#include <vector>
#include <raylib.h>
#include "typedef.hpp"

class World;
class IsometricView;
class Atlas;

// rlgl low-level entry points used by the raw draw path (TODO 3.2).
//
// rlgl.h declares `static rlglData RLGL`, so including it here would create a
// second, disconnected RLGL instance. Instead we link against the symbols
// raylib already compiled into libraylib.a (which use raylib's own RLGL) and
// declare just the handful we call. RLAPI is empty for static linking, so these
// are plain extern "C" symbols.
extern "C" {
unsigned int rlLoadVertexArray(void);
bool rlEnableVertexArray(unsigned int vaoId);
void rlDisableVertexArray(void);
unsigned int rlLoadVertexBuffer(const void *buffer, int size, bool dynamic);
void rlUnloadVertexBuffer(unsigned int vboId);
void rlUnloadVertexArray(unsigned int vaoId);
void rlSetVertexAttribute(unsigned int index, int compSize, int type, bool normalized, int stride, int offset);
void rlEnableVertexAttribute(unsigned int index);
void rlDrawVertexArray(int offset, int count);
void rlUpdateVertexBuffer(unsigned int bufferId, const void *data, int dataSize, int offset);
void rlEnableTexture(unsigned int id);
void rlDisableTexture(void);
void rlEnableShader(unsigned int id);
void rlDisableShader(void);
void rlSetShader(unsigned int id, int *locs);
void rlSetUniform(int locIndex, const void *value, int uniformType, int count);
void rlSetUniformMatrix(int locIndex, Matrix mat);
Matrix rlGetMatrixModelview(void);
Matrix rlGetMatrixProjection(void);
void rlDrawRenderBatchActive(void);
unsigned int rlGetShaderIdDefault(void);
int *rlGetShaderLocsDefault(void);
}

// One vertex of the static-tile VBO. Interleaved, 20 bytes, 4-byte aligned:
//   pos  (2xf32) @ 0   -> default-shader attribute 0 (vertexPosition)
//   uv   (2xf32) @ 8   -> default-shader attribute 1 (vertexTexCoord)
//   color(4xu8 ) @ 16  -> default-shader attribute 3 (vertexColor, normalized)
// The 2-component position is valid: gl_Position z defaults to 0.0, matching the
// batch path (which also draws at z=0).
struct CacheVertex {
    f32 px, py;
    f32 u, v;
    u8 r, g, b, a;
};
static_assert(sizeof(CacheVertex) == 20, "CacheVertex must pack to 20 bytes");

// All atlas sprites laid out in a single horizontal row, uploaded as one GL
// texture. This lets the static-tile VBO sample every sprite from one texture
// (one bind) instead of one DrawTexturePro per atlas.
struct MergedTexture {
    Texture2D tex{};
    int merged_width = 0;
    int merged_height = 0;
    int offset_x[8] = {0};
    int count = 0;

    MergedTexture() = default;
    MergedTexture(const MergedTexture &) = delete;
    MergedTexture &operator=(const MergedTexture &) = delete;
    MergedTexture(MergedTexture &&other) noexcept
        : tex(other.tex), merged_width(other.merged_width), merged_height(other.merged_height),
          count(other.count) {
        for (int i = 0; i < 8; ++i) offset_x[i] = other.offset_x[i];
        other.tex.id = 0;
    }
    MergedTexture &operator=(MergedTexture &&other) noexcept {
        if (this != &other) {
            unload();
            tex = other.tex;
            merged_width = other.merged_width;
            merged_height = other.merged_height;
            for (int i = 0; i < 8; ++i) offset_x[i] = other.offset_x[i];
            count = other.count;
            other.tex.id = 0;
        }
        return *this;
    }
    ~MergedTexture() { unload(); }

    void unload() {
        if (tex.id != 0)
            UnloadTexture(tex);
        tex.id = 0;
    }

    // Build the merged texture from the atlas list (in tileset order). Each atlas
    // is read back, converted to RGBA32, and drawn into a single row.
    static MergedTexture build(const std::vector<const Atlas *> &atlases);
};

// Per-cell record: vertex range [offset, offset+count) in the cache VBO for this
// cell's static content. offset == -1 means the cell is empty.
struct CacheCellRec {
    int offset = -1;
    int count = 0;
    CacheCellRec() = default;
    CacheCellRec(int off, int cnt) : offset(off), count(cnt) {}
};

// The static-tile cache (TODO 3.2). All non-empty cells' static + animated tiers
// are emitted once into a unified VBO and drawn as a handful of
// glDrawArrays(GL_TRIANGLES) segments (one per visible cell) instead of one
// DrawTexturePro per tile. Animated tiers are re-emitted in place when the
// animation steps; transitions stay on the raylib batch path.
class StaticTileCache {
public:
    StaticTileCache();
    ~StaticTileCache();
    StaticTileCache(const StaticTileCache &) = delete;
    StaticTileCache &operator=(const StaticTileCache &) = delete;

    // (Re)build the vertex buffer from the current world. Emits every non-empty
    // cell's static + animated tiers, recording per-cell vertex ranges.
    void rebuild(const World &world, const IsometricView &iso, const MergedTexture &merged);

    // Per-frame entry point (TODO 3.5): stores the camera for the MVP, then
    // rebuilds and/or re-uploads the VBO only when needed. The cache is
    // invalidated by world mutations (dirty()), animation steps, or a change
    // in the tile-scale signature (zoom). Camera panning needs no rebuild —
    // the camera lives in the MVP matrix, not in the vertices.
    void frame_begin(const World &world, const IsometricView &iso, const MergedTexture &merged);

    // Begin the raw-GL draw path: flushes the raylib batch, binds the merged
    // texture, sets the MVP (with camera translation), and binds the VAO.
    void begin_raw_draw();

    // End the raw-GL draw path: unbinds the VAO and texture.
    void end_raw_draw();

    // Mark that an animation stepped; the animated tiers' UVs must be re-emitted.
    void note_anim_step();

    // Mark the cache dirty (world content or animation changed): the next
    // frame_begin will rebuild the vertices and re-upload the VBO.
    void dirty() { built_ = false; uploaded_ = false; }

    // Whether a cell has any cached (static) content.
    bool has_cell(usize x, usize y) const;
    // The vertex range for a cell, or (-1, 0) if empty.
    CacheCellRec cell_rec(usize x, usize y) const;

    // Draw the vertex range [offset, offset+count) with the merged texture bound.
    void draw_segment(int offset, int count) const;

    // Draw the entire VBO in one call (no active transitions — the whole VBO
    // is the static scene; off-screen quads are GPU-clipped for nearly free).
    void draw_whole() const { rlDrawVertexArray(0, valid_hi_); }

    usize total_vertices() const { return vertices_.size(); }

private:
    // Lazily create the GL VBO/VAO on the first frame (the cache can be rebuilt
    // before any GL context exists, e.g. during a headless test).
    void ensure_gl();

    // Point the VAO's attribute pointers at the (re)allocated VBO and enable the
    // attribute arrays. Must run while the VAO is current; re-run after any
    // VBO reallocation (the pointers bind to the buffer object, not its data).
    void bind_attributes();

    void upload();

    void emit_quad(usize atlas_idx, usize sprite_idx, float gx, float gy, Color tint,
                   const IsometricView &iso, const MergedTexture &merged);

    std::vector<CacheVertex> vertices_;   // CPU-side source of truth
    std::vector<CacheCellRec> cells_;     // indexed by y * w + x
    int width_ = 0;
    int height_ = 0;
    unsigned int tex_id_ = 0;
    f32_2 camera_{};

    bool gl_ready_ = false;
    bool built_ = false;     // vertices_/cells_ are valid for the current world + scale
    bool uploaded_ = false;  // VBO contents match vertices_
    unsigned int scale_sig_ = 0;
    unsigned int vao_ = 0;
    unsigned int vbo_ = 0;
    int vbo_count_ = 0;   // vertex count the current VBO was allocated for
    int valid_lo_ = 0;   // vertex range known to be current on the GPU
    int valid_hi_ = 0;
};

#endif
