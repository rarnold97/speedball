#include "app/profiles.hpp"

#include <fstream>
#include <gtest/gtest.h>
#include <random>
#include <sstream>
#ifndef _WIN32
#include <fcntl.h>
#include <signal.h>
#include <sys/file.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace speedball {
namespace detail { bool read_profile_stream(std::istream& input, std::string& bytes); }
namespace {
class FailingReadBuffer : public std::streambuf {
    int_type underflow() override { throw std::ios_base::failure("simulated read error"); }
};

TEST(ProfilesStream, ReadErrorDoesNotPublishBytes)
{
    FailingReadBuffer buffer;
    std::istream input(&buffer);
    std::string bytes = "unchanged";
    EXPECT_FALSE(detail::read_profile_stream(input, bytes));
    EXPECT_EQ(bytes, "unchanged");
    std::istream throwing(&buffer);
    throwing.exceptions(std::ios::badbit);
    EXPECT_NO_THROW(EXPECT_FALSE(detail::read_profile_stream(throwing, bytes)));
    EXPECT_EQ(bytes, "unchanged");
    std::istringstream complete("{\"version\":1}");
    EXPECT_TRUE(detail::read_profile_stream(complete, bytes));
    EXPECT_EQ(bytes, "{\"version\":1}");
}
class Profiles : public ::testing::Test {
protected:
    const std::filesystem::path dir = std::filesystem::temp_directory_path() /
        ("speedball-profiles-" + std::to_string(std::random_device{}()));
    const std::filesystem::path file = dir / "profiles.json";
    void SetUp() override { ASSERT_TRUE(std::filesystem::create_directory(dir)); }
    void TearDown() override { std::filesystem::remove_all(dir); }
};

TEST_F(Profiles, FindsExactIdWithoutChangingRankingOrFile)
{
    ProfileBook book(file);
    const auto first = book.create("Zoe").value();
    const auto second = book.create("Alex").value();
    ASSERT_NE(book.find(first), nullptr);
    EXPECT_EQ(book.find(first)->name, "Zoe");
    ASSERT_NE(book.find(second), nullptr);
    EXPECT_EQ(book.find(second)->name, "Alex");
    EXPECT_EQ(book.find(0), nullptr);
    EXPECT_EQ(book.ranked()[0].id, second);
    EXPECT_EQ(ProfileBook(file).ranked().size(), 2u);
}

TEST_F(Profiles, PersistsZeroNamesakesAndRankedTotals)
{
    ProfileBook book(file);
    ASSERT_TRUE(book.available());
    const auto zoe = book.create("Zoe").value();
    const auto alex = book.create("Alex").value();
    EXPECT_EQ(book.ranked().front().id, alex);
    const auto zero_rows = ProfileBook(file).ranked();
    ASSERT_EQ(zero_rows.size(), 2u);
    for (const auto& row : zero_rows) {
        EXPECT_EQ(row.wins, 0u);
        EXPECT_EQ(row.losses, 0u);
        for (auto count : row.by_character) EXPECT_EQ(count, 0u);
    }
    const std::array players{Participation{zoe, Side::Right, Character::Chester},
                             Participation{alex, Side::Left, Character::Kurt}};
    ASSERT_TRUE(book.record(Side::Right, players));
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].id, zoe);
    EXPECT_EQ(rows[0].wins, 1u);
    EXPECT_EQ(rows[0].by_character.at(static_cast<size_t>(Character::Chester)), 1u);
    EXPECT_EQ(rows[1].losses, 1u);
    EXPECT_EQ(rows[1].wins, 0u);
    EXPECT_EQ(rows[1].by_character.at(static_cast<size_t>(Character::Kurt)), 0u);
    const auto namesake = book.create("Alex").value();
    EXPECT_NE(alex, namesake);
    EXPECT_EQ(ProfileBook(file).ranked().size(), 3u);
}

TEST_F(Profiles, RejectsMalformedUtf8WithoutChangingFileOrLeavingStaging)
{
    ProfileBook book(file);
    const auto id = book.create("Alex").value();
    std::ifstream before_stream(file, std::ios::binary);
    const std::string before{std::istreambuf_iterator<char>(before_stream), {}};
    EXPECT_NO_THROW(EXPECT_FALSE(book.create(std::string("bad\xff", 4))));
    const auto rows = book.ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].id, id);
    EXPECT_EQ(rows[0].wins, 0u);
    std::ifstream after_stream(file, std::ios::binary);
    EXPECT_EQ(std::string(std::istreambuf_iterator<char>(after_stream), {}), before);
    auto lock = file;
    lock += ".lock";
    for (const auto& entry : std::filesystem::directory_iterator(dir))
        EXPECT_TRUE(entry.path() == file || entry.path() == lock);
}

TEST_F(Profiles, FailedSaveDoesNotPublishCreateOrRecord)
{
    ProfileBook book(file);
    ASSERT_TRUE(book.available());
    const auto id = book.create("Alex").value();
    const auto backup = dir / "backup.json";
    std::filesystem::rename(file, backup);
    ASSERT_TRUE(std::filesystem::create_directory(file));
    EXPECT_FALSE(book.create("No phantom"));
    const std::array players{Participation{id, Side::Left, Character::Kurt}};
    EXPECT_FALSE(book.record(Side::Left, players));
    const auto rows = book.ranked();
    ASSERT_EQ(rows.size(), 1u);
    EXPECT_EQ(rows[0].id, id);
    EXPECT_EQ(rows[0].wins, 0u);
    EXPECT_EQ(rows[0].losses, 0u);
    for (auto count : rows[0].by_character) EXPECT_EQ(count, 0u);
    ASSERT_TRUE(std::filesystem::remove(file));
    std::filesystem::rename(backup, file);
    const auto reopened = ProfileBook(file).ranked();
    ASSERT_EQ(reopened.size(), 1u);
    EXPECT_EQ(reopened[0].id, id);
    EXPECT_EQ(reopened[0].wins, 0u);
    EXPECT_EQ(reopened[0].losses, 0u);
}

#ifndef _WIN32
TEST_F(Profiles, RecoversAfterLockHolderDies)
{
    ProfileBook initial(file);
    const auto id = initial.create("Alex").value();
    auto lock = file;
    lock += ".lock";
    int ready[2];
    ASSERT_EQ(pipe(ready), 0);
    const auto child = fork();
    ASSERT_GE(child, 0);
    if (child == 0) {
        close(ready[0]);
        const int fd = open(lock.c_str(), O_CREAT | O_RDWR, 0600);
        const char status = fd >= 0 && flock(fd, LOCK_EX | LOCK_NB) == 0 ? '1' : '0';
        if (write(ready[1], &status, 1) != 1 || status != '1') _exit(1);
        for (;;) pause();
    }
    close(ready[1]);
    char status = 0;
    const auto received = read(ready[0], &status, 1);
    close(ready[0]);
    ProfileBook while_locked(file);
    const bool rejected = !while_locked.create("Busy");
    const int killed = kill(child, SIGKILL);
    int result = 0;
    const auto waited = waitpid(child, &result, 0);
    ASSERT_EQ(received, 1);
    ASSERT_EQ(status, '1');
    EXPECT_TRUE(rejected);
    ASSERT_EQ(killed, 0);
    ASSERT_EQ(waited, child);
    ASSERT_TRUE(WIFSIGNALED(result));
    ProfileBook fresh(file);
    ASSERT_TRUE(fresh.create("Zoe"));
    const auto rows = ProfileBook(file).ranked();
    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].id, id);
    EXPECT_EQ(rows[0].name, "Alex");
}
#endif

TEST_F(Profiles, RejectsStaleWriters)
{
    ProfileBook first(file), stale(file);
    ASSERT_TRUE(first.create("Alex"));
    std::string original;
    {
        std::ifstream in(file, std::ios::binary);
        original.assign(std::istreambuf_iterator<char>(in), {});
    }
    EXPECT_FALSE(stale.create("Zoe"));
    EXPECT_TRUE(stale.ranked().empty());
    {
        std::ifstream after(file, std::ios::binary);
        EXPECT_EQ(std::string(std::istreambuf_iterator<char>(after), {}), original);
    }
    ProfileBook second(file);
    const auto id = first.ranked().front().id;
    const std::array players{Participation{id, Side::Left, Character::Kurt}};
    ASSERT_TRUE(first.record(Side::Left, players));
    EXPECT_FALSE(second.record(Side::Right, players));
    EXPECT_EQ(ProfileBook(file).ranked().front().wins, 1u);
    EXPECT_EQ(second.ranked().front().losses, 0u);
}

TEST_F(Profiles, RejectsSymlinkDestinations)
{
    const auto target = dir / "target";
    { std::ofstream out(target); out << "original"; }
    std::error_code error;
    std::filesystem::create_symlink(target, file, error);
    if (error) GTEST_SKIP() << "symlinks unavailable: " << error.message();
    EXPECT_FALSE(ProfileBook(file).available());
    EXPECT_TRUE(std::filesystem::is_symlink(file));
    std::filesystem::remove(file);
    ProfileBook book(file);
    ASSERT_TRUE(book.available());
    std::filesystem::create_symlink(target, file);
    EXPECT_FALSE(book.create("Alex"));
    EXPECT_TRUE(std::filesystem::is_symlink(file));
    std::ifstream in(target);
    EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), "original");
    std::filesystem::remove(file);
    std::filesystem::create_symlink(dir / "absent", file);
    EXPECT_FALSE(ProfileBook(file).available());
    EXPECT_FALSE(book.create("Alex"));
    EXPECT_TRUE(std::filesystem::is_symlink(file));
}

TEST_F(Profiles, RejectsDuplicateJsonKeys)
{
    for (const std::string text : {R"({"version":1,"version":1,"profiles":[]})",
                                   R"({"version":1,"profiles":[],"profiles":[]})",
                                   R"({"version":1,"profiles":[{"id":1,"id":1,"name":"Alex","wins":0,"losses":0,"by_character":{"Layne":0,"Scott":0,"Kurt":0,"Chris":0,"Fred":0,"Trent":0,"Chester":0,"Maynard":0}}]})",
                                   R"({"version":1,"profiles":[{"id":1,"name":"Alex","wins":0,"losses":0,"by_character":{"Layne":0,"Layne":0,"Scott":0,"Kurt":0,"Chris":0,"Fred":0,"Trent":0,"Chester":0,"Maynard":0}}]})"}) {
        { std::ofstream out(file); out << text; }
        ProfileBook book(file);
        EXPECT_FALSE(book.available());
        EXPECT_FALSE(book.create("Zoe"));
        std::ifstream in(file);
        EXPECT_EQ(std::string(std::istreambuf_iterator<char>(in), {}), text);
    }
}

TEST_F(Profiles, RejectsInvalidBatchAndProtectsExistingFile)
{
    ProfileBook book(file);
    EXPECT_TRUE(book.record(Side::Left, {}));
    EXPECT_FALSE(std::filesystem::exists(file));
    const auto id = book.create("Alex").value();
    const std::array duplicate{Participation{id, Side::Left, Character::Kurt}, Participation{id, Side::Right, Character::Kurt}};
    EXPECT_FALSE(book.record(Side::Left, duplicate));
    const std::array unknown{Participation{id, Side::Left, Character::Kurt}, Participation{id + 1, Side::Right, Character::Kurt}};
    EXPECT_FALSE(book.record(Side::Left, unknown));
    EXPECT_EQ(book.ranked().front().wins, 0u);
    EXPECT_EQ(book.ranked().front().losses, 0u);
    const std::string zero = R"({"Layne":0,"Scott":0,"Kurt":0,"Chris":0,"Fred":0,"Trent":0,"Chester":0,"Maynard":0})";
    const std::string row = "{\"id\":1,\"name\":\"Alex\",\"wins\":0,\"losses\":0,\"by_character\":" + zero + "}";
    for (const auto& text : {std::string("{"), "{\"version\":1,\"profiles\":[" + row + "," + row + "]}",
                             std::string("{\"version\":2,\"profiles\":[]}"),
                             "{\"version\":1,\"profiles\":[{\"id\":1,\"name\":\"Alex\",\"wins\":-1,\"losses\":0,\"by_character\":" + zero + "}]}",
                             "{\"version\":1,\"profiles\":[{\"id\":1,\"name\":\"Alex\",\"wins\":1,\"losses\":0,\"by_character\":" + zero + "}]}"}) {
        SCOPED_TRACE(text);
        { std::ofstream out(file); out << text; }
        ProfileBook invalid(file);
        EXPECT_FALSE(invalid.available());
        EXPECT_FALSE(invalid.create("new"));
        std::ifstream in(file);
        std::stringstream actual; actual << in.rdbuf();
        EXPECT_EQ(actual.str(), text);
    }
    const auto parent = dir / "not-directory";
    { std::ofstream out(parent); out << "x"; }
    ProfileBook unwritable(parent / "profiles.json");
    EXPECT_FALSE(unwritable.create("no phantom"));
    EXPECT_TRUE(unwritable.ranked().empty());
    ProfileBook disabled(std::nullopt);
    EXPECT_FALSE(disabled.available());
    EXPECT_FALSE(disabled.create("no"));
}
}
}
