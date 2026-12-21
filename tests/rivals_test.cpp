#include "app/rivals.hpp"
#include "app/dlc_pack.hpp"
#include <gtest/gtest.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <random>
#include <set>
#include <system_error>
#include <utility>

namespace speedball {
namespace {
namespace fs = std::filesystem;
TEST(CpuRoster, OrderAndFallback)
{
    const auto pack_path = fs::path(SPEEDBALL_TEST_DLC_PACK);
    const auto pack = discover_dlc(pack_path.parent_path().parent_path(), {});
    ASSERT_TRUE(pack);
    fs::path temp;
    std::random_device random;
    for (int attempt = 0; attempt < 100; ++attempt) {
        auto candidate = fs::temp_directory_path() / ("speedball-rivals-" + std::to_string(random()));
        std::error_code error;
        if (fs::create_directory(candidate, error)) {
            temp = std::move(candidate);
            break;
        }
        ASSERT_TRUE(!error || error == std::errc::file_exists) << error.message();
    }
    ASSERT_FALSE(temp.empty()) << "Could not create a unique temporary directory";
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code error; fs::remove_all(path, error); }
    } cleanup{temp};
    ASSERT_TRUE(fs::create_directory(temp / "dlc"));
    fs::copy(pack_path, temp / "dlc/character-pack-01", fs::copy_options::recursive);
    ASSERT_TRUE(discover_dlc(temp, std::nullopt));
    std::ofstream dialogue(temp / "dlc/character-pack-01/dialogue/fred.json");
    ASSERT_TRUE(dialogue.is_open());
    dialogue << R"({"quips":[],"deathQuotes":["ok"]})";
    dialogue.close();
    ASSERT_TRUE(dialogue) << "Failed to write or close corrupted dialogue";
    const auto invalid = discover_dlc(temp, std::nullopt);
    ASSERT_FALSE(invalid);
    const auto base = available_rivals(nullptr);
    const auto rejected = available_rivals(invalid ? &*invalid : nullptr);
    const auto full = available_rivals(&*pack);
    EXPECT_EQ(rejected, base);
    ASSERT_EQ(base.size(), 4u);
    ASSERT_EQ(full.size(), 8u);
    constexpr std::array names{"Layne", "Fred", "Kurt", "Trent", "Scott", "Chester", "Chris", "Maynard"};
    constexpr std::array base_names{"Layne", "Kurt", "Scott", "Chris"};
    std::set<Character> keys;
    for (std::size_t i = 0; i < full.size(); ++i) {
        const auto& rival = full[i];
        EXPECT_EQ(character_names[static_cast<std::size_t>(rival.character)], names[i]);
        EXPECT_TRUE(keys.insert(rival.character).second);
        EXPECT_FALSE(rival.style.empty());
        ASSERT_FALSE(rival.habit.empty());
        EXPECT_EQ(rival.habit.back(), '.');
        EXPECT_EQ(std::count(rival.habit.begin(), rival.habit.end(), '.'), 1);
    }
    for (std::size_t i = 0; i < base.size(); ++i)
        EXPECT_EQ(character_names[static_cast<std::size_t>(base[i].character)], base_names[i]);
}
}
}
