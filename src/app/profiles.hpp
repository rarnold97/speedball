#pragma once

#include "app/goal_banner.hpp"
#include "match/match.hpp"

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace speedball {
using ProfileId = std::uint64_t;
struct Profile {
    ProfileId id{};
    std::string name;
    std::uint64_t wins{}, losses{};
    std::array<std::uint64_t, character_names.size()> by_character{};
};
struct Participation {
    ProfileId id;
    Side team;
    Character character;
};
class ProfileBook {
public:
    explicit ProfileBook(std::optional<std::filesystem::path> file);
    std::optional<ProfileId> create(std::string name);
    bool record(Side winner, std::span<const Participation> players);
    std::vector<Profile> ranked() const;
    // The returned pointer remains valid until this book is modified.
    const Profile* find(ProfileId id) const;
    bool available() const { return available_; }
private:
    bool save(const std::vector<Profile>& profiles);
    std::optional<std::filesystem::path> file_;
    std::vector<Profile> profiles_;
    std::optional<std::string> loaded_bytes_;
    bool available_{};
};
}
