#include "app/dlc_pack.hpp"
#include "view/png_image.hpp"

#include <algorithm>
#include <fstream>
#include <nlohmann/json.hpp>
#include <stdexcept>

namespace speedball {
namespace {
namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr std::array ids{"05-backwards-cap", "06-black-leather", "07-flame-tattoos", "08-stage-mic"};
constexpr std::array names{"Fred", "Trent", "Chester", "Maynard"};
constexpr std::array dialogue_files{"fred.json", "trent.json", "chester.json", "maynard.json"};

void require(bool ok) {
    if (!ok) throw std::runtime_error("Invalid character pack");
}

// All callers construct relative paths from trusted constants, never from JSON.
fs::path asset(const fs::path& root, const fs::path& relative, std::uintmax_t limit) {
    auto path = root;
    for (const auto& part : relative) {
        path /= part;
        require(!fs::is_symlink(fs::symlink_status(path)));
    }
    require(fs::is_regular_file(path) && fs::file_size(path) <= limit);
    return path;
}

Json document(const fs::path& root, const fs::path& relative) {
    std::ifstream input(asset(root, relative, 256 * 1024), std::ios::binary);
    return Json::parse(input, [](int depth, Json::parse_event_t, Json&) {
        require(depth < 64);
        return true;
    });
}

std::string text(const Json& value) {
    auto s = value.get<std::string>();
    require(s.find_first_not_of(" \t\r\n") != s.npos &&
            std::ranges::none_of(s, [](unsigned char c) { return c < 32 || c == 127; }));
    return s;
}
std::vector<std::string> lines(const Json& array) {
    require(array.is_array() && !array.empty());
    std::vector<std::string> result;
    for (const auto& value : array) result.push_back(text(value));
    return result;
}

void sheet(const fs::path& root, const std::string& id, const Json& entry, const char* facing, bool crouch) {
    const auto stem = id + (crouch ? "-crouch-" : "-") + facing;
    const auto dir = fs::path("sprites/characters") / id / "sheets";
    const auto metadata = dir / (stem + ".json"), image = dir / (stem + ".png");
    require(entry.at("metadata") == metadata.generic_string() && entry.at("image") == image.generic_string());
    const auto doc = document(root, metadata);
    const int cols = crouch ? 4 : 6, rows = crouch ? 2 : 4;
    const auto& frames = doc.at("frames");
    require(doc.at("pivotPixels").at("x") == 64 && doc.at("pivotPixels").at("y") == 116 &&
            doc.at("meta").at("image") == image.filename().string() &&
            frames.is_object() && frames.size() == static_cast<unsigned>(rows * cols));
    std::array<bool, 24> used{};
    for (const auto& item : frames) {
        const auto& r = item.at("frame");
        auto cell = [&](const char* key, int count) {
            const auto& v = r.at(key);
            require(v.is_number_integer() && v >= 0 && v < count * 128);
            int pixel = v.get<int>();
            require(pixel % 128 == 0);
            return pixel / 128;
        };
        auto& occupied = used[cell("x", cols) + cols * cell("y", rows)];
        require(!occupied && r.at("w") == 128 && r.at("h") == 128);
        occupied = true;
    }
    read_png(asset(root, image, 4 * 1024 * 1024), 128 * cols, 128 * rows);
}

std::optional<DlcPack> load(const fs::path& base) {
    if (base.empty()) return std::nullopt;
    try {
        const auto root = base / "dlc/character-pack-01";
        require(!fs::is_symlink(base / "dlc") && !fs::is_symlink(root));
        const auto doc = document(root, "manifest.json");
        require(doc.at("id") == "character-pack-01" && doc.at("type") == "character-pack" &&
                doc.at("schemaVersion").is_number_integer() && doc.at("schemaVersion") == 1);
        text(doc.at("version"));
        const auto& chars = doc.at("characters");
        require(chars.is_array() && chars.size() == ids.size());
        DlcPack pack{root, {}};
        for (const auto& c : chars) {
            auto id = text(c.at("id"));
            const auto found = std::ranges::find(ids, id);
            require(found != ids.end());
            const auto index = found - ids.begin();
            const auto dialogue = fs::path("dialogue") / dialogue_files[index];
            require(pack.characters[index].id.empty() && c.at("displayName") == names[index] &&
                    c.at("dialogue") == dialogue.generic_string());
            const auto phrases = document(root, dialogue);
            pack.characters[index] = {id, names[index], text(c.at("bioName")), text(c.at("bio")),
                                      lines(phrases.at("quips")), lines(phrases.at("deathQuotes"))};
            for (bool crouch : {false, true}) for (const char* facing : {"right", "left"})
                sheet(root, id, c.at(crouch ? "crouchSheets" : "sheets").at(facing), facing, crouch);
        }
        return pack;
    } catch (const Json::exception&) {
        return std::nullopt;
    } catch (const std::runtime_error&) {
        return std::nullopt;
    }
}
}

std::optional<DlcPack> discover_dlc(const fs::path& runtime_root, const std::optional<fs::path>& preferences_dir) {
    if (auto pack = load(runtime_root)) return pack;
    return preferences_dir ? load(*preferences_dir) : std::nullopt;
}
}
