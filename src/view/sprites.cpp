#include "view/sprites.hpp"
#include "view/png_image.hpp"

#include <fstream>
#include <stdexcept>
#include <string>
#include <utility>

#include <nlohmann/json.hpp>

namespace speedball {
namespace {

template<int Cols, int Rows>
SpriteAtlas<Cols * Rows> load_atlas(const std::filesystem::path& stem)
{
    constexpr int cell = 128;
    SpriteAtlas<Cols * Rows> sheet;
    try {
        std::ifstream metadata(stem.string() + ".json");
        const auto json = nlohmann::json::parse(metadata);
        const auto& pivot = json.at("pivotPixels");
        if (pivot.at("x") != 64 || pivot.at("y") != 116)
            throw std::runtime_error("unexpected foot anchor");
        sheet.anchor_x = 64;
        sheet.anchor_y = 116;
        const auto& frames = json.at("frames");
        if (!frames.is_object() || frames.size() != sheet.frames.size())
            throw std::runtime_error("expected " + std::to_string(sheet.frames.size()) + " frames");
        std::array<bool, Cols * Rows> occupied{};
        for (const auto& item : frames) {
            const auto& f = item.at("frame");
            const auto valid_axis = [](const nlohmann::json& value, int count) {
                return value.is_number_integer() && value >= 0 && value < count * cell && value.get<int>() % cell == 0;
            };
            if (!valid_axis(f.at("x"), Cols) || !valid_axis(f.at("y"), Rows) ||
                f.at("w") != cell || f.at("h") != cell)
                throw std::runtime_error("invalid frame rectangle");
            Rect r{f.at("x"), f.at("y"), cell, cell};
            const auto index = r.y / cell * Cols + r.x / cell;
            if (occupied[index]) throw std::runtime_error("duplicate or missing grid cell");
            occupied[index] = true;
            sheet.frames[index] = r;
        }

        auto pixels = read_png(stem.string() + ".png", Cols * cell, Rows * cell);
        sheet.width = pixels.width;
        sheet.height = pixels.height;
        sheet.rgba = std::move(pixels.rgba);
    } catch (const std::exception& error) {
        throw std::runtime_error(stem.string() + " (.png/.json): " + error.what());
    }
    return sheet;
}

}

SpriteSheet load_movement_sheet(const std::filesystem::path& stem)
{
    return load_atlas<6, 4>(stem);
}

CompanionSheet load_companion_sheet(const std::filesystem::path& stem)
{
    return load_atlas<4, 2>(stem);
}

std::array<SpriteSheet, 8> load_sheets(const std::filesystem::path& root)
{
    std::array<SpriteSheet, 8> sheets;
    std::size_t index = 0;
    for (const std::string character : base_sprite_ids)
        for (const char* facing : {"right", "left"})
            sheets[index++] = load_movement_sheet(root / character / "sheets" / (character + '-' + facing));
    return sheets;
}

}
