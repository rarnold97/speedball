#include "app/profiles.hpp"

#include <algorithm>
#include <chrono>
#include <cctype>
#include <fstream>
#include <limits>
#include <nlohmann/json.hpp>
#include <set>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace speedball {
namespace detail {
bool read_profile_stream(std::istream& input, std::string& bytes)
{
    std::string content;
    char buffer[4096];
    try {
        for (;;) {
            input.read(buffer, sizeof(buffer));
            content.append(buffer, static_cast<std::size_t>(input.gcount()));
            if (input.bad()) return false;
            if (input.eof()) break;
            if (input.fail()) return false;
        }
    } catch (const std::ios_base::failure&) {
        return false;
    }
    bytes = std::move(content);
    return true;
}
}
namespace {
using json = nlohmann::json;
bool nonblank(const std::string& name)
{
    return std::any_of(name.begin(), name.end(), [](unsigned char c) { return !std::isspace(c); });
}
bool number(const json& value, std::uint64_t& result)
{
    if (value.is_number_unsigned()) { result = value.get<std::uint64_t>(); return true; }
    if (!value.is_number_integer()) return false;
    const auto signed_value = value.get<std::int64_t>();
    if (signed_value < 0) return false;
    result = static_cast<std::uint64_t>(signed_value);
    return true;
}
bool valid_side(Side side) { return side == Side::Left || side == Side::Right; }

bool read_destination(const std::filesystem::path& path, std::optional<std::string>& bytes)
{
    std::error_code error;
    const auto status = std::filesystem::symlink_status(path, error);
    if (error) return error == std::errc::no_such_file_or_directory;
    if (!std::filesystem::exists(status)) return true;
    if (!std::filesystem::is_regular_file(status)) return false;
    std::ifstream input(path, std::ios::binary);
    if (!input) return false;
    std::string content;
    if (!detail::read_profile_stream(input, content)) return false;
    bytes = std::move(content);
    return true;
}

class Guard {
public:
    explicit Guard(const std::filesystem::path& path)
    {
#ifdef _WIN32
        handle_ = CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
        if (handle_ == INVALID_HANDLE_VALUE) return;
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(handle_, &info) || (info.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DIRECTORY)) ||
            !LockFileEx(handle_, LOCKFILE_EXCLUSIVE_LOCK | LOCKFILE_FAIL_IMMEDIATELY, 0, 1, 0, &overlap_)) {
            CloseHandle(handle_);
            handle_ = INVALID_HANDLE_VALUE;
        }
#else
        fd_ = open(path.c_str(), O_RDWR | O_CREAT | O_NOFOLLOW | O_CLOEXEC, 0600);
        if (fd_ >= 0 && flock(fd_, LOCK_EX | LOCK_NB) != 0) { close(fd_); fd_ = -1; }
#endif
    }
    ~Guard()
    {
#ifdef _WIN32
        if (handle_ != INVALID_HANDLE_VALUE) { UnlockFileEx(handle_, 0, 1, 0, &overlap_); CloseHandle(handle_); }
#else
        if (fd_ >= 0) close(fd_);
#endif
    }
    bool locked() const
    {
#ifdef _WIN32
        return handle_ != INVALID_HANDLE_VALUE;
#else
        return fd_ >= 0;
#endif
    }
    Guard(const Guard&) = delete;
    Guard& operator=(const Guard&) = delete;
private:
#ifdef _WIN32
    HANDLE handle_ = INVALID_HANDLE_VALUE;
    OVERLAPPED overlap_{};
#else
    int fd_ = -1;
#endif
};
}

ProfileBook::ProfileBook(std::optional<std::filesystem::path> file) : file_(std::move(file))
{
    if (!file_ || file_->empty()) return;
    if (!read_destination(*file_, loaded_bytes_)) return;
    if (!loaded_bytes_) { available_ = true; return; }
    try {
        std::vector<std::set<std::string>> keys;
        bool duplicate = false;
        auto callback = [&](int, json::parse_event_t event, json& value) {
            if (event == json::parse_event_t::object_start) keys.emplace_back();
            else if (event == json::parse_event_t::key && !keys.back().insert(value.get<std::string>()).second) duplicate = true;
            else if (event == json::parse_event_t::object_end) keys.pop_back();
            return true;
        };
        auto data = json::parse(*loaded_bytes_, callback);
        if (duplicate || !data.is_object() || !data.contains("version") || !data.contains("profiles")) return;
        std::uint64_t version;
        if (!number(data.at("version"), version) || version != 1 || !data.at("profiles").is_array()) return;
        std::vector<Profile> loaded;
        std::set<ProfileId> ids;
        for (const auto& item : data.at("profiles")) {
            if (!item.is_object() || !item.contains("id") || !item.contains("name") || !item.contains("wins") ||
                !item.contains("losses") || !item.contains("by_character")) return;
            Profile profile;
            if (!number(item.at("id"), profile.id) || !profile.id || !ids.insert(profile.id).second ||
                !item.at("name").is_string() || !number(item.at("wins"), profile.wins) ||
                !number(item.at("losses"), profile.losses)) return;
            profile.name = item.at("name").get<std::string>();
            if (!nonblank(profile.name)) return;
            const auto& buckets = item.at("by_character");
            if (!buckets.is_object() || buckets.size() != character_names.size()) return;
            std::uint64_t total = 0;
            for (std::size_t i = 0; i < character_names.size(); ++i) {
                const std::string key(character_names[i]);
                if (!buckets.contains(key) || !number(buckets.at(key), profile.by_character[i]) ||
                    profile.by_character[i] > std::numeric_limits<std::uint64_t>::max() - total) return;
                total += profile.by_character[i];
            }
            if (total != profile.wins) return;
            loaded.push_back(std::move(profile));
        }
        profiles_ = std::move(loaded);
        available_ = true;
    } catch (const json::exception&) { return; }
}

bool ProfileBook::save(const std::vector<Profile>& profiles)
{
    if (!available_ || !file_ || file_->filename().empty()) return false;
    json data = {{"version", 1}, {"profiles", json::array()}};
    for (const auto& profile : profiles) {
        json buckets = json::object();
        for (std::size_t i = 0; i < character_names.size(); ++i) buckets[std::string(character_names[i])] = profile.by_character[i];
        data["profiles"].push_back({{"id", profile.id}, {"name", profile.name}, {"wins", profile.wins},
                                     {"losses", profile.losses}, {"by_character", std::move(buckets)}});
    }
    std::string serialized;
    try {
        serialized = data.dump(2);
    } catch (const json::exception&) {
        return false;
    }
    serialized += '\n';
    auto lock = *file_;
    lock += ".lock";
    std::error_code error;
    Guard guard(lock);
    if (!guard.locked()) return false;
    std::optional<std::string> current;
    if (!read_destination(*file_, current) || current != loaded_bytes_) return false;
    auto staging = *file_;
    staging += ".tmp-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    if (!std::filesystem::create_directory(staging, error)) return false;
    const auto temporary = staging / "profiles.json";
    std::ofstream output(temporary, std::ios::binary);
    output << serialized;
    output.close();
    bool saved = false;
    current.reset();
    if (output && read_destination(*file_, current) && current == loaded_bytes_) {
        std::filesystem::rename(temporary, *file_, error);
        saved = !error;
        if (saved) loaded_bytes_ = std::move(serialized);
    }
    if (!saved) std::filesystem::remove(temporary, error);
    std::filesystem::remove(staging, error);
    return saved;
}

std::optional<ProfileId> ProfileBook::create(std::string name)
{
    if (!available_ || !nonblank(name)) return std::nullopt;
    ProfileId maximum = 0;
    for (const auto& profile : profiles_) maximum = std::max(maximum, profile.id);
    if (maximum == std::numeric_limits<ProfileId>::max()) return std::nullopt;
    auto updated = profiles_;
    updated.push_back(Profile{maximum + 1, std::move(name)});
    if (!save(updated)) return std::nullopt;
    profiles_ = std::move(updated);
    return maximum + 1;
}

bool ProfileBook::record(Side winner, std::span<const Participation> players)
{
    if (!available_ || !valid_side(winner)) return false;
    if (players.empty()) return true;
    auto updated = profiles_;
    std::set<ProfileId> ids;
    for (const auto& player : players) {
        const auto index = static_cast<std::size_t>(player.character);
        if (!valid_side(player.team) || index >= character_names.size() || !ids.insert(player.id).second) return false;
        auto it = std::find_if(updated.begin(), updated.end(), [&](const Profile& p) { return p.id == player.id; });
        if (it == updated.end()) return false;
        auto& counter = player.team == winner ? it->wins : it->losses;
        if (counter == std::numeric_limits<std::uint64_t>::max()) return false;
        if (player.team == winner) {
            if (it->by_character[index] == std::numeric_limits<std::uint64_t>::max()) return false;
            ++it->by_character[index];
        }
        ++counter;
    }
    if (!save(updated)) return false;
    profiles_ = std::move(updated);
    return true;
}

const Profile* ProfileBook::find(ProfileId id) const
{
    const auto it = std::ranges::find(profiles_, id, &Profile::id);
    return it == profiles_.end() ? nullptr : &*it;
}

std::vector<Profile> ProfileBook::ranked() const
{
    auto result = profiles_;
    std::sort(result.begin(), result.end(), [](const Profile& a, const Profile& b) {
        if (a.wins != b.wins) return a.wins > b.wins;
        if (a.name != b.name) return a.name < b.name;
        return a.id < b.id;
    });
    return result;
}
}
