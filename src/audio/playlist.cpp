#include "audio/playlist.hpp"

#include <algorithm>
#include <cctype>
#include <numeric>

namespace speedball {

static std::vector<std::filesystem::path> mp3_files(const std::filesystem::path& directory)
{
    std::vector<std::filesystem::path> tracks;
    std::error_code error;
    for (std::filesystem::recursive_directory_iterator it(directory, std::filesystem::directory_options::skip_permission_denied, error), end;
         !error && it != end; it.increment(error)) {
        std::error_code entry_error;
        if (!it->is_regular_file(entry_error)) continue;
        auto extension = it->path().extension().string();
        std::ranges::transform(extension, extension.begin(), [](unsigned char ch) { return std::tolower(ch); });
        if (extension == ".mp3") tracks.push_back(it->path());
    }
    std::ranges::sort(tracks);
    return tracks;
}

std::vector<std::filesystem::path> find_match_tracks(const std::filesystem::path& directory, const std::filesystem::path& extra)
{
    auto tracks = mp3_files(directory);
    if (!extra.empty()) {
        const auto additional = mp3_files(extra);
        tracks.insert(tracks.end(), additional.begin(), additional.end());
    }
    return tracks;
}

ShuffleCycle::ShuffleCycle(std::size_t track_count, std::mt19937::result_type seed)
    : track_count_(track_count), random_(seed) {}

std::optional<std::size_t> ShuffleCycle::next()
{
    if (track_count_ == 0) return {};
    if (played_ == order_.size()) {
        const auto previous = order_;
        order_.resize(track_count_);
        std::iota(order_.begin(), order_.end(), std::size_t{0});
        std::ranges::shuffle(order_, random_);
        if (!previous.empty()) {
            if (track_count_ > 2 && order_.front() == previous.back()) {
                const auto other = std::uniform_int_distribution<std::size_t>(1, track_count_ - 1)(random_);
                std::swap(order_.front(), order_[other]);
            }
            if (track_count_ > 1 && order_ == previous)
                std::iter_swap(order_.end()-1, order_.end()-2);
        }
        played_ = 0;
    }
    return order_[played_++];
}

}
