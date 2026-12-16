#include "app/dlc_pack.hpp"
#include <gtest/gtest.h>
#include <fstream>
#include <random>

namespace speedball {
namespace {
namespace fs = std::filesystem;
class DlcDiscovery : public ::testing::Test {
protected:
    const fs::path assets = fs::path(SPEEDBALL_TEST_ASSETS).parent_path().parent_path();
    const fs::path temp = fs::temp_directory_path() / ("speedball-dlc-" + std::to_string(std::random_device{}()));
    const fs::path relative = "dlc/character-pack-01";
    const fs::path pack = temp / relative;
    void SetUp() override {
        ASSERT_TRUE(fs::create_directory(temp));
        fs::create_directory(temp / "dlc");
        fs::copy(assets / relative, pack, fs::copy_options::recursive);
    }
    void TearDown() override { fs::remove_all(temp); }
};
TEST_F(DlcDiscovery, DoesNotRequireTitleAndPrefersRuntime) {
    fs::remove_all(pack / "title-screen");
    auto found = discover_dlc(temp, assets);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->root, pack);
    EXPECT_EQ(found->characters[0].name, "Fred");
    EXPECT_EQ(found->characters[3].quips.size(), 25u);
}
TEST_F(DlcDiscovery, BrokenDialogueFallsBackToPreferences) {
    std::ofstream(pack / "dialogue/fred.json") << R"({"quips":[],"deathQuotes":["ok"]})";
    EXPECT_FALSE(discover_dlc(temp, std::nullopt));
    auto found = discover_dlc(temp, assets);
    ASSERT_TRUE(found);
    EXPECT_EQ(found->root, assets / relative);
}
TEST_F(DlcDiscovery, RemovingInstalledPackLeavesBaseGameOnNextDiscovery) {
    ASSERT_TRUE(discover_dlc(temp / "runtime", temp));
    fs::remove_all(pack);
    EXPECT_FALSE(discover_dlc(temp / "runtime", temp));
}
TEST_F(DlcDiscovery, RejectsTraversalEvenWhenItResolvesInsidePack) {
    auto path = pack / "manifest.json";
    std::ifstream input(path);
    std::string manifest{std::istreambuf_iterator<char>(input), {}};
    input.close();
    manifest.insert(manifest.find("dialogue/fred.json"), "dialogue/../");
    std::ofstream(path) << manifest;
    EXPECT_FALSE(discover_dlc(temp, std::nullopt));
}
}
}
