#pragma once

#include <array>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace speedball {
struct DlcCharacter {
    std::string id, name, bio_name, bio;
    std::vector<std::string> quips, death_quotes;
};
struct DlcPack {
    std::filesystem::path root;
    std::array<DlcCharacter, 4> characters;
};
std::optional<DlcPack> discover_dlc(const std::filesystem::path& runtime_root,
                                    const std::optional<std::filesystem::path>& preferences_dir);
}
