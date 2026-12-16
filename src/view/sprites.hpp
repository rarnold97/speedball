#pragma once

#include "platform/window.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace speedball {

template<std::size_t FrameCount>
struct SpriteAtlas {
    int width{}, height{}, anchor_x{}, anchor_y{};
    std::array<Rect, FrameCount> frames;
    std::vector<std::uint8_t> rgba;
};

using SpriteSheet = SpriteAtlas<24>;
using CompanionSheet = SpriteAtlas<8>;

inline constexpr std::array base_sprite_ids{"01-leather-jacket", "02-spiked-hair", "03-oval-glasses", "04-tank-top"};

std::array<SpriteSheet, 8> load_sheets(const std::filesystem::path& root);
SpriteSheet load_movement_sheet(const std::filesystem::path& stem);
CompanionSheet load_companion_sheet(const std::filesystem::path& stem);

}
