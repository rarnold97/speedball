#pragma once

#include "match/match.hpp"
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <string_view>
#include <string>
#include <vector>

struct SDL_Renderer;

namespace speedball {

struct DlcPack;
struct SetupFrame;

// At 4x, a 32-unit player maps one-to-one onto its 128-pixel source cell.
inline constexpr int arena_render_scale = 4;
constexpr int arena_scale_for(int viewport_width)
{
    if (viewport_width >= 8 * arena::width) return 8;
    if (viewport_width >= 6 * arena::width) return 6;
    return arena_render_scale;
}

struct SeatPose {
    float x{}, y{};
    int frame{};
    bool left{};
    bool right_team{};
    bool airborne{};
    std::size_t character{};
    int player_number{};
    bool crouching{};
    int companion_frame{-1}; // -1: movement; 0–3: crouch transition/hold; 4–7: dash.
};

inline constexpr float jump_circle_lifetime = static_cast<float>(jump_orb_lifetime_ticks * tick_seconds);

struct JumpCircle { float x, y, age; bool right_team; };
struct SlidePuff { float x, y, progress; int direction; };


struct PowerAimView { int seat; float dx, dy; int seconds_left; };

struct ArenaFrame {
    arena::MapId map{};
    std::array<SeatPose, 4> seats;
    float ball_x{}, ball_y{};
    std::array<int, 2> meters{3, 3};
    float time{};
    float dissolve{};
    int seat_count{4};
    bool defending_right{true};
    std::vector<JumpCircle> jump_circles;
    std::vector<SlidePuff> slide_puffs;
    std::string banner;
    float banner_drip{-1};
    bool kickoff_countdown{};
    bool death_quote{};
    bool rose{};
    std::array<std::string_view, 4> quips{};
    std::array<bool, 4> heat_ready{};
    std::array<int, 4> fire_seconds{};
    std::optional<PowerAimView> power_aim;
};

struct QuipBubble {
    int seat, mouth_x, mouth_y;
    int x, y, width, height;
    std::vector<std::string_view> lines;
};
std::vector<QuipBubble> layout_quips(const ArenaFrame& frame);

class ArenaView {
public:
    ArenaView(SDL_Renderer& renderer, const std::filesystem::path& assets, const DlcPack* pack = nullptr);
    ~ArenaView();
    void draw_frame(const ArenaFrame& frame);
    void draw_setup(const SetupFrame& frame);

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

}
