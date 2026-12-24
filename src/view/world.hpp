#ifndef WORLD_HPP_
#define WORLD_HPP_

#include <algorithm>
#include <vector>
#include <array>
#include <fstream>

#include "isoview.hpp"
#include "staticcache.hpp"
#include "typedef.hpp"
#include "util.hpp"

#include "cereal/types/vector.hpp"
#include "cereal/types/array.hpp"
#include "cereal/archives/binary.hpp"

#include "bxzstr/bxzstr.hpp"

using u8_8 = std::array<u8, 8>;

// Each row of a_items is one eight-frame animation, stored by its first sprite.
struct Pickup {
    const char* name = "";
    u8 row = 0;
    static constexpr u8 atlas = IsometricView::ANIMATED_ITEMS_ATLAS, frames = 8;
    constexpr u8 sprite() const { return row * frames; }
};
inline constexpr std::array<Pickup, 4> gem_types{{
    {"Coins", 0}, {"Blue Gems", 6}, {"Green Gems", 7}, {"Stars", 8}
}};

enum class Item { Nitro, Count };
inline constexpr std::array<Pickup, static_cast<usize>(Item::Count)> item_types{{
    {"Nitro Potion", 10}
}};

struct WorldElement {
    constexpr static u8 END = U8MAX;
    constexpr static u8 SKIP = U8MAX - 1;

    // Logical tileset in the existing level format. Robots share the player texture.
    static constexpr u8 ROBOT = 4;
    static constexpr Color ROBOT_TINT{100, 100, 100, 255};

    // NOTE: only use stacked_tiles with SKIP and END for tile stack control, the other arrays depend on this one (second one in init list)
    // TODO: refactor
    struct WorldElementInit {
        u8_8 stacked_tiles;
        u8_8 tileset;
        u8_8 animation_steps;

        WorldElementInit(u8 tileset, u8 tile_idx, u8 animation_steps = 0)
            : tileset({ tileset }), stacked_tiles({ tile_idx, END }), animation_steps({ animation_steps }) {}

        WorldElementInit(u8_8 tileset, u8_8 stacked_tiles, u8_8 animation_steps = {0})
            : tileset(tileset), stacked_tiles(stacked_tiles), animation_steps(animation_steps) {}
            
        static WorldElementInit MOVABLE_CRATE_RED()     { return WorldElementInit(0, 35); }
        static WorldElementInit MOVABLE_CRATE_GREEN()   { return WorldElementInit(0, 36); }
        static WorldElementInit MOVABLE_CRATE_BLUE()    { return WorldElementInit(0, 37); }
        static WorldElementInit MOVABLE_CRATE_YELLOW()  { return WorldElementInit(0, 38); }
        static WorldElementInit MOVABLE_CRATE_BLANK()   { return WorldElementInit(0, 39); }

        static WorldElementInit MOVABLE_CRATE_SHADOW_RED()    { return WorldElementInit(0, 40); }
        static WorldElementInit MOVABLE_CRATE_SHADOW_GREEN()  { return WorldElementInit(0, 41); }
        static WorldElementInit MOVABLE_CRATE_SHADOW_BLUE()   { return WorldElementInit(0, 42); }
        static WorldElementInit MOVABLE_CRATE_SHADOW_YELLOW() { return WorldElementInit(0, 43); }
        static WorldElementInit MOVABLE_CRATE_SHADOW_BLANK()  { return WorldElementInit(0, 44); }

        static WorldElementInit METAL_GATE_CLOSED_RED()    { return WorldElementInit(0, 45); }
        static WorldElementInit METAL_GATE_CLOSED_GREEN()  { return WorldElementInit(0, 46); }
        static WorldElementInit METAL_GATE_CLOSED_BLUE()   { return WorldElementInit(0, 47); }
        static WorldElementInit METAL_GATE_CLOSED_YELLOW() { return WorldElementInit(0, 48); }
        static WorldElementInit METAL_GATE_CLOSED_BLANK()  { return WorldElementInit(0, 49); }

        static WorldElementInit METAL_GATE_OPEN_RED()    { return WorldElementInit(0, 50); }
        static WorldElementInit METAL_GATE_OPEN_GREEN()  { return WorldElementInit(0, 51); }
        static WorldElementInit METAL_GATE_OPEN_BLUE()   { return WorldElementInit(0, 52); }
        static WorldElementInit METAL_GATE_OPEN_YELLOW() { return WorldElementInit(0, 53); }
        static WorldElementInit METAL_GATE_OPEN_BLANK()  { return WorldElementInit(0, 54); }

        static WorldElementInit ROBOT_IDLE() { return WorldElementInit(ROBOT, 0, 4); }
        static WorldElementInit PLAYER_IDLE()           { return WorldElementInit(3, 0, 4); }
        static WorldElementInit PLAYER_MOVE_UP_RIGHT()  { return WorldElementInit(3, 4, 4); }
        static WorldElementInit PLAYER_MOVE_DOWN_LEFT() { return WorldElementInit(3, 8, 4); }
        static WorldElementInit PLAYER_MOVE_FAST()      { return WorldElementInit(3, 12, 4); }

        static WorldElementInit PLAYER_MOVING(f32_2 delta, bool running) {
            if (running) return PLAYER_MOVE_FAST();
            return delta.x > 0 || delta.y < 0 ? PLAYER_MOVE_UP_RIGHT() : PLAYER_MOVE_DOWN_LEFT();
        }
    };

    u8_8 stacked_tiles; // NOTE: only use stacked_tiles with SKIP and END for tile stack control, the other arrays depend on this one
    u8_8 tileset;
    u8_8 animation_steps;
    u8_8 anim_step;
    
    WorldElement() 
        : stacked_tiles({ END }),
          tileset({0}), animation_steps({0}), anim_step({0}) {}
        
    WorldElement(const WorldElementInit& init)
        : stacked_tiles(init.stacked_tiles), 
          tileset(init.tileset), animation_steps(init.animation_steps), anim_step({0}) {}

    // TODO: turn to "in set" when refactoring to avoid magic
    bool is_player(usize idx = 0) const {
        return tileset[idx] == IsometricView::PLAYER_ATLAS;
    }

    // TODO: turn to "in set" when refactoring to avoid magic
    bool is_movable(usize idx = 0) const {
        return (tileset[idx] == 0 and (stacked_tiles[idx+1] == END) and (
            stacked_tiles[idx] == 35 or stacked_tiles[idx] == 36 or stacked_tiles[idx] == 37 or stacked_tiles[idx] == 38 or stacked_tiles[idx] == 39
        ));
    }

    bool is_robot(usize i = 0) const {
        return tileset[i] == ROBOT && stacked_tiles[i] != END && (i == 0 || !empty());
    }
    bool has_robot() const { return is_robot() || (!empty() && is_robot(1)); }
    usize atlas(usize i) const { return is_robot(i) ? IsometricView::PLAYER_ATLAS : tileset[i]; }
    Color tint(usize i) const { return is_robot(i) ? ROBOT_TINT : WHITE; }

    // Animation phases are visual only and aren't serialized with the level.
    void randomize_item_frames() {
        for (usize i = 0; i < stacked_tiles.size() && stacked_tiles[i] != END; ++i) {
            const int frames = animation_steps[i];
            if (tileset[i] == IsometricView::ANIMATED_ITEMS_ATLAS && stacked_tiles[i] != SKIP && frames > 1)
                anim_step[i] = GetRandomValue(0, frames - 1);
        }
    }

    template<usize N>
    int pickup_kind(usize idx, const std::array<Pickup, N>& types) const {
        if (tileset[idx] == Pickup::atlas && animation_steps[idx] == Pickup::frames)
            for (usize i = 0; i < N; ++i)
                if (stacked_tiles[idx] == types[i].sprite())
                    return static_cast<int>(i);
        return -1;
    }

    int gem_kind(usize idx = 0) const { return pickup_kind(idx, gem_types); }
    int item_kind(usize idx = 0) const { return pickup_kind(idx, item_types); }
    bool pickup_at(usize idx) const { return gem_kind(idx) >= 0 || item_kind(idx) >= 0; }

    bool has_shadow() const {
        return tileset[0] == 0 && stacked_tiles[0] >= 40 && stacked_tiles[0] < 45;
    }

    // A shadow shares its ground plane with the pickup or crate above it.
    usize pickup_layer() const { return has_shadow() ? 1 : 0; }

    bool has_floor_overlay() const {
        return is_walkable_movable_stack() || is_robot(1) || (has_shadow() && is_pickup());
    }

    // Pickups block crates. Only a player can enter and consume one.
    bool is_pickup() const {
        const usize layer = pickup_layer();
        return pickup_at(layer) && stacked_tiles[layer + 1] == END;
    }

    bool player_can_enter() const {
        return empty() || is_walkable() || is_pickup();
    }

    // TODO: turn to "in set" when refactoring to avoid magic
    bool is_walkable(usize idx = 0) const {
        return (tileset[idx] == 0 and (stacked_tiles[idx+1] == END) and (
            stacked_tiles[idx] == 40 or stacked_tiles[idx] == 41 or stacked_tiles[idx] == 42 or stacked_tiles[idx] == 43 or stacked_tiles[idx] == 44 or
            stacked_tiles[idx] == 50 or stacked_tiles[idx] == 51 or stacked_tiles[idx] == 52 or stacked_tiles[idx] == 53 or stacked_tiles[idx] == 54
        ));
    }

    // TODO: turn to "in set" when refactoring to avoid magic
    bool is_walkable_movable_stack(usize idx = 0) const {
        return (tileset[idx] == 0 and tileset[idx+1] == 0 and stacked_tiles[idx+2] == END) and (
            stacked_tiles[idx] == 40 or stacked_tiles[idx] == 41 or stacked_tiles[idx] == 42 or stacked_tiles[idx] == 43 or stacked_tiles[idx] == 44 or
            stacked_tiles[idx] == 50 or stacked_tiles[idx] == 51 or stacked_tiles[idx] == 52 or stacked_tiles[idx] == 53 or stacked_tiles[idx] == 54
        ) and (
            stacked_tiles[idx+1] == 35 or stacked_tiles[idx+1] == 36 or stacked_tiles[idx+1] == 37 or stacked_tiles[idx+1] == 38 or stacked_tiles[idx+1] == 39
        );
    }

    void push_front(const WorldElement& other) {
        if (stacked_tiles[stacked_tiles.size() - 1] == END)
            stacked_tiles[stacked_tiles.size() - 2] = END;

        for (i64 i = stacked_tiles.size() - 1; i > 0; --i) {
            stacked_tiles[i] = stacked_tiles[i-1];
            tileset[i] = tileset[i-1];
            animation_steps[i] = animation_steps[i-1];
            anim_step[i] = anim_step[i-1];
        }

        stacked_tiles[0] = other.stacked_tiles[0];
        tileset[0] = other.tileset[0];
        animation_steps[0] = other.animation_steps[0];
        anim_step[0] = 0;
    }

    void erase_layer(usize layer) {
        for (usize i = layer; i + 1 < stacked_tiles.size(); ++i) {
            stacked_tiles[i] = stacked_tiles[i + 1];
            tileset[i] = tileset[i + 1];
            animation_steps[i] = animation_steps[i + 1];
            anim_step[i] = anim_step[i + 1];
            if (stacked_tiles[i] == END)
                break;
        }
    }

    static constexpr usize MAX_TILES = std::tuple_size<u8_8>::value - 1; // Reserve END.

    usize stack_size() const {
        usize count = 0;
        while (count < stacked_tiles.size() && stacked_tiles[count] != END)
            ++count;
        return count;
    }

    void push_end(const WorldElement& other) {
        for (usize i = 0; i < MAX_TILES; ++i)
            if (stacked_tiles[i] == END) {
                stacked_tiles[i] = other.stacked_tiles[0];
                tileset[i] = other.tileset[0];
                animation_steps[i] = other.animation_steps[0];
                anim_step[i] = other.anim_step[0];
                stacked_tiles[i+1] = END;
                return;
            }
    }

    void pop_end() {
        for (i64 i = 1; i < stacked_tiles.size(); ++i)
            if (stacked_tiles[i] == END) {
                stacked_tiles[i] = 0;
                stacked_tiles[i-1] = END;
                return;
            }
    }

    bool operator==(const WorldElement& other) const { 
        return tileset == other.tileset and stacked_tiles == other.stacked_tiles and animation_steps == other.animation_steps;
    }
    
    bool operator!=(const WorldElement& other) const { return !(*this == other); }
    bool empty() const { return stacked_tiles[0] == END; }

    template<class Archive> void serialize(Archive& ar) { ar(stacked_tiles, tileset, animation_steps); }
};

struct WorldTransition {
    static constexpr u8 VERTICAL_STEPS = 3;
    enum class Motion { Move, Lower, Raise, Sink };
    Motion motion = Motion::Move;
    static WorldTransition vertical(usize x, usize y, Motion motion, const WorldElement& sprite,
                                    const WorldElement& end = {}) {
        WorldTransition t({float(x), float(y)}, x, y, {0, 0}, sprite, end, VERTICAL_STEPS);
        t.motion = motion;
        return t;
    }
    WorldElement elem;
    WorldElement on_end;
    usize end_x, end_y;
    f32_2 start, position;
    f32_2 increment;
    u8 anim_steps_left;

    // Careful: this doesn't care about end coordinates, it's just stepping in the direction of the increment!
    WorldTransition(f32_2 start_pos, 
                    usize target_x, usize target_y, 
                    f32_2 move_increment, 
                    const WorldElement& transition_elem, 
                    const WorldElement& final_elem,      // WorldElement() for none.
                    u8 animation_steps)
        : start(start_pos), 
          end_x(target_x), 
          end_y(target_y), 
          position(start_pos), 
          increment(move_increment), 
          elem(transition_elem), 
          on_end(final_elem), 
          anim_steps_left(animation_steps) {}

    WorldTransition()
        : start(f32_2{ 0.0f, 0.0f }), 
          end_x(0), 
          end_y(0), 
          position(f32_2{ 0.0f, 0.0f }), 
          increment(f32_2{ 0.0f, 0.0f }), 
          elem(), 
          on_end(), 
          anim_steps_left(0) {}

    bool empty() const { return elem.empty(); }
    void clear() { elem = WorldElement(); }
};

class World {
private:
    std::vector<WorldElement> world;

    // One contiguous log across moves. Only the first write to each cell
    // records its original stack, even if several effects touch it.
    struct CellChange {
        usize index = 0;
        WorldElement previous;
    };
    std::vector<CellChange> changes;
    std::vector<bool> recorded;
    usize change_start = USIZEMAX;

    std::vector<WorldTransition> tile_transitions;
    WorldTransition player_transition;
    // The animation spans tile boundaries. Only a stop resets its phase.
    unsigned player_ticks = 0;
    void update_actor_frames();
    usize w, h;
    IsometricView& iso;
    mutable StaticTileCache cache_;
    const MergedTexture& merged_;

    // Per-frame scratch: active transitions bucketed by the rounded cell they draw
    // in (see draw(), TODO 2.4). Not world state, not serialized.
    struct DrawCell {
        usize idx;               // y * w + x of the rounded cell
        const WorldTransition* t; // transition to draw (player or tile)
    };
    mutable std::vector<DrawCell> draw_cells;

    // F9 debug aid: when set, draw() renders the whole scene through the
    // raylib batch (exactly the old tree's path) so the raw static-tile path
    // can be A/B compared.
    mutable bool batch_statics_debug_ = false;

    void draw_transition(const WorldTransition& t) const;
    void draw_tile_stack(const WorldElement& elem, f32_2 position) const;

public:
    World(usize width, usize height, IsometricView& iso, MergedTexture& merged)
        : w(width), h(height), iso(iso), merged_(merged), world(width * height) {}

    StaticTileCache& cache() { return cache_; }
    const StaticTileCache& cache() const { return cache_; }

    usize begin_changes();
    void end_changes();
    void undo_changes(usize start);
    void set(usize x, usize y, const WorldElement& elem);
    void unset(usize x, usize y) { set(x, y, WorldElement()); }

    void toggle_batch_statics() { batch_statics_debug_ = !batch_statics_debug_; }
    bool batch_statics_debug() const { return batch_statics_debug_; }

    void move_player(const WorldTransition& tran) {
        player_transition = tran;
        update_actor_frames();
    }
    void set_player_running(bool running);
    bool is_player_moving() const { return !player_transition.empty(); }
    
    void move_tile(const WorldTransition& tran) { tile_transitions.push_back(tran); }
    bool is_tile_moving() const { return tile_transitions.size() != 0; }

    bool is_oob(usize x, usize y) const { return x >= width() or y >= height(); }
    WorldElement get(usize x, usize y) const { return world[y * w + x]; }
    const WorldElement& get_ref(usize x, usize y) const { return world[y * w + x]; }
    
    usize width() const { return w; }
    usize height() const { return h; }
    usize size() const { return world.size(); }
    const WorldElement* data() const { return world.data(); }
    WorldElement* data() { return world.data(); }
    void clear() { std::fill(world.begin(), world.end(), WorldElement()); }
    void resize(usize w, usize h) { world.resize(w * h); }

    void draw() const; 
    void validate_sprites() const;
    void step_animations();
    void step_transitions();

    friend class StaticTileCache;

    // Keep the original amd64 file format even when size_t is 32 bits (wasm32).
    template<class Archive> void serialize(Archive& ar) {
        std::uint64_t width = w, height = h;
        ar(width, height, world);
        if constexpr (Archive::is_loading::value) {
            w = static_cast<usize>(width);
            h = static_cast<usize>(height);
        }
    }
};

using El = WorldElement::WorldElementInit;

#endif