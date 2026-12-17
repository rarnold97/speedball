#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <random>
#include <vector>

namespace speedball {

std::vector<std::filesystem::path> find_match_tracks(const std::filesystem::path& directory, const std::filesystem::path& extra = {});

class ShuffleCycle {
public:
    ShuffleCycle(std::size_t track_count, std::mt19937::result_type seed);
    std::optional<std::size_t> next();

private:
    std::size_t track_count_{};
    std::mt19937 random_;
    std::vector<std::size_t> order_;
    std::size_t played_{};
};

}
