#include "view/setup_view.hpp"

#include "app/dlc_pack.hpp"

#include <algorithm>
#include <cstdio>

namespace speedball {

namespace {
std::string profile_totals(const Profile& profile)
{
    return " W:" + std::to_string(profile.wins) + " L:" + std::to_string(profile.losses);
}

std::string profile_suffix(const Profile& profile)
{
    return " ID:" + std::to_string(profile.id) + profile_totals(profile);
}
}

ProfileNameWindow profile_name_window(std::string_view name, std::size_t offset, std::size_t width)
{
    constexpr std::string_view glyphs = " ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789[]?!'&,.:;/-<>%";
    ProfileNameWindow result;
    std::size_t scalar = 0;
    for (std::size_t i = 0; i < name.size(); ++scalar) {
        const auto first = static_cast<unsigned char>(name[i]);
        std::uint32_t value = first;
        std::size_t length = 1;
        if (first >= 0xc2 && first <= 0xf4) {
            const std::size_t n = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
            if (i + n <= name.size()) {
                std::uint32_t candidate = first & (0x7f >> n);
                bool valid = true;
                for (std::size_t j = 1; j < n; ++j) {
                    const auto byte = static_cast<unsigned char>(name[i + j]);
                    if ((byte & 0xc0) != 0x80) { valid = false; break; }
                    candidate = (candidate << 6) | (byte & 0x3f);
                }
                const std::uint32_t minimum = n == 2 ? 0x80 : n == 3 ? 0x800 : 0x10000;
                if (valid && candidate >= minimum && candidate <= 0x10ffff && !(candidate >= 0xd800 && candidate <= 0xdfff)) {
                    value = candidate;
                    length = n;
                }
            }
        }
        i += length;
        if (scalar < offset) continue;
        std::string piece;
        if (value < 0x80 && glyphs.find(static_cast<char>(value)) != std::string_view::npos)
            piece = static_cast<char>(value);
        else {
            char token[16];
            std::snprintf(token, sizeof token, "<U-%04X>", static_cast<unsigned>(value));
            piece = token;
        }
        if (piece.size() > width - result.text.size()) { result.more = true; break; }
        result.text += piece;
    }
    return result;
}

std::size_t profile_name_width(const Profile& profile)
{
    const auto width = 75 - profile_suffix(profile).size();
    return width < 10 ? 75 - profile_totals(profile).size() : width;
}

std::vector<ProfileLine> profile_lines(const ProfilePanel& panel)
{
    std::vector<ProfileLine> lines;
    float y = 6;
    const auto add = [&](std::string text) {
        if (text.size() > 77) text.resize(77);
        lines.push_back({6, y, 1, std::move(text)});
        y += 7;
    };
    add(panel.page == ProfilePage::Leaderboard ? "LEADERBOARD" : panel.origin == ProfileOrigin::Seat ? "PLAYER " + std::to_string(panel.player) + " PROFILE" : "PROFILE");
    if (panel.page == ProfilePage::Create) {
        constexpr std::size_t draft_width = 71;
        add("NAME: " + panel.draft.substr(panel.draft.size() > draft_width ? panel.draft.size() - draft_width : 0));
        add(std::string("CHARACTER: ") + (panel.glyph == ' ' ? "SPACE" : std::string(1, panel.glyph)));
        if (panel.origin != ProfileOrigin::Seat && panel.owner) {
            if (panel.owner->kind == InputKind::Controller) {
                add("D-PAD: LETTER  A: ADD  UP: DELETE");
                add("START: SAVE  B: CANCEL");
            } else if (panel.owner->instance == 0) {
                add("A/D: LETTER  SPACE: ADD  W: DELETE");
                add("E: SAVE  Q: CANCEL");
            } else {
                add("LEFT/RIGHT: LETTER  ENTER: ADD  UP: DELETE");
                add("RSHIFT: SAVE  BACKSPACE: CANCEL");
            }
        } else {
            add("LEFT/RIGHT: LETTER   CONFIRM: ADD   UP: DELETE");
            add("START: SAVE   BACK: CANCEL");
        }
    } else if (panel.page == ProfilePage::Picker) {
        const auto first = panel.first_saved();
        const auto count = panel.rows.size() + first;
        const auto start = panel.cursor > 12 ? panel.cursor - 12 : 0;
        for (auto i = start; i < std::min(count, start + 13); ++i) {
            std::string label = first == 2 && i == 0 ? "GUEST" : i == first - 1 ? (first == 2 ? "CREATE PROFILE" : "Create new profile") : profile_name_window(panel.rows[i-first].name, i == panel.cursor ? panel.name_offset : 0, 50).text + " ID:" + std::to_string(panel.rows[i-first].id);
            add(std::string(i == panel.cursor ? "> " : "  ") + label);
        }
        add("CHOICE " + std::to_string(panel.cursor + 1) + "/" + std::to_string(count));
        add("UP/DOWN: SELECT   LEFT/RIGHT: NAME");
        add("CONFIRM: CHOOSE   BACK: CANCEL");
    } else if (panel.rows.empty()) {
        add("NO PROFILES YET");
        add("BACK: RETURN");
    }
    else {
        const auto start = panel.cursor / 2 * 2;
        for (auto i = start; i < std::min(panel.rows.size(), start + 2); ++i) {
            const auto& row = panel.rows[i];
            const auto offset = i == panel.cursor ? panel.name_offset : 0;
            const auto suffix = profile_suffix(row);
            const auto width = profile_name_width(row);
            const auto name = profile_name_window(row.name, offset, width).text;
            if (75 - suffix.size() < 10) {
                add(std::string(i == panel.cursor ? "> " : "  ") + name + profile_totals(row));
                add("  ID:" + std::to_string(row.id));
            } else add(std::string(i == panel.cursor ? "> " : "  ") + name + suffix);
            constexpr std::array<std::size_t, 8> order{0, 2, 1, 3, 4, 5, 6, 7};
            for (int group = 0; group < 4; ++group) {
                std::string text = "  ";
                for (int j = 0; j < 2; ++j) {
                    const auto k = order[group * 2 + j];
                    text += std::string(character_names[k]) + ":" + std::to_string(row.by_character[k]) + " ";
                }
                add(text);
            }
        }
        add("PAGE " + std::to_string(start / 2 + 1) + "/" + std::to_string((panel.rows.size() + 1) / 2));
        add("UP/DOWN: ROW   LEFT/RIGHT: NAME   BACK: RETURN");
    }
    if (!panel.message.empty()) add(panel.message);
    return lines;
}

SetupFrame make_setup_frame(const LobbyState& lobby, const DlcPack* pack)
{
    constexpr std::array<std::string_view, 4> descriptions{
        "The psychologists couldn't understand him with their books and degrees. His gift of self has been raped, and his privacy raked. He is here to make his opponents a pile of them bones. Again.",
        "He knows you want what is on his mind. After a harsh breakup with his art-school girlfriend, he is feeling very dead and bloated. He feels like a creep, so he left on a southern train to treat his wounded hand.",
        "Plagued by stomach pain, he drinks Pennyroyal tea. Mosquitos and his lobito heavy on his mind, Kurt questions whether he is dumb or just happy. He just hopes he can finally find his friends, in his head, even if he thinks he is ugly.",
        "Chris Laments about how the seasons just roll on by, as he waits in solitude, like a stone. After falling through black days, hopes that one more time around, he might get it, in order to defeat the legendary spoonman."};
    SetupFrame frame{};
    frame.title_choice = lobby.title_choice;
    frame.cpu_setup = lobby.cpu_setup;
    frame.rivals = available_rivals(pack);
    frame.solo_map = lobby.seats[0].vote;
    if (lobby.cpu_setup) {
        frame.mode = lobby.cpu_setup->mode;
        const int humans = lobby.cpu_setup->mode == Mode::OneVsOne ? 1 : 2;
        for (int i = 0; i < humans; ++i)
            if (lobby.cpu_setup->vacant[i]) { frame.missing_player = i + 1; break; }
    }
    frame.has_dlc = pack != nullptr;
    frame.roster_page = pack ? lobby.roster_page : 0;
    frame.title = lobby.title;
    frame.mode = lobby.cpu_setup ? lobby.cpu_setup->mode : lobby.mode;
    frame.ready = ready(lobby);
    frame.voting = lobby.voting;
    frame.winner = lobby.winner;
    if (frame.voting) {
        for (int i = 0; i < 4; ++i) {
            const auto& seat = lobby.seats[i];
            if (seat.input && seat.team) frame.votes.push_back({i+1,seat.vote,*seat.team,seat.vote_locked});
        }
        return frame;
    }
    for (int i = 0; i < 4; ++i) {
        const int x = 5 + i % 2 * 157, y = 17 + i / 2 * 73;
        auto& card = frame.cards[i];
        card = {{x,y,153,71}, {x+2,y+9,30,30}, {x+33,y+13,117,39}, character_names[i], descriptions[i]};
        card.character = i + frame.roster_page * 4;
        if (frame.roster_page) {
            const auto& character = pack->characters[i];
            card.name = character.bio_name.empty() ? character.name : character.bio_name;
            card.description = character.bio;
        }
        const auto columns = static_cast<std::size_t>(card.description_bounds.width / bio_character_width);
        auto remaining = card.description;
        while (!remaining.empty()) {
            auto length = remaining.size() <= columns ? remaining.size() : remaining.rfind(' ', columns);
            if (length == std::string_view::npos || length == 0) length = columns;
            card.description_lines.push_back(remaining.substr(0, length));
            remaining.remove_prefix(length);
            if (remaining.starts_with(' ')) remaining.remove_prefix(1);
        }
    }
    constexpr std::size_t lines_per_page = 7;
    for (const auto& card : frame.cards)
        frame.bio_pages = std::max(frame.bio_pages, (card.description_lines.size() + lines_per_page - 1) / lines_per_page);
    frame.bio_page = lobby.bio_page % frame.bio_pages;
    for (auto& card : frame.cards) {
        auto& lines = card.description_lines;
        if (lines.empty()) continue;
        const auto start = std::min(frame.bio_page, (lines.size()-1) / lines_per_page) * lines_per_page;
        lines.erase(lines.begin(), lines.begin() + start);
        if (lines.size() > lines_per_page) lines.resize(lines_per_page);
    }
    for (int i = 0; i < lobby_seat_limit; ++i) {
        const auto& seat = lobby.seats[i];
        const std::string number = "P" + std::to_string(i+1);
        if (!seat.input) {
            const int limit = lobby.cpu_setup ? (frame.mode == Mode::OneVsOne ? 1 : 2) : (lobby.mode == Mode::OneVsOne ? 2 : 4);
            if (i < limit) frame.seat_status[i] = number + (lobby.cpu_setup && lobby.cpu_setup->vacant[i] ? " CONFIRM TO REJOIN" : " PRESS CONFIRM TO JOIN");
            continue;
        }
        const Side team = seat.team.value_or(seat.cursor_team);
        const char* team_name = team == Side::Left ? "PURPLE" : "GREEN";
        if (!seat.status.empty()) frame.seat_status[i] = number + " " + std::string(seat.status);
        else if (!seat.team) frame.seat_status[i] = number + " CHOOSE: " + team_name;
        else frame.seat_status[i] = number + (seat.locked ? " LOCKED" : " PICK A CHARACTER");
    }
    for (int i = 0; i < 4; ++i) {
        const auto& seat = lobby.seats[i];
        if (!seat.input || !seat.team) continue;
        const int pick = static_cast<int>(seat.character);
        if (lobby.cpu_setup || (pack && pick / 4 != frame.roster_page))
            frame.seat_status[i] += ": " + std::string(pick < 4 ? character_names[pick] : std::string_view(pack->characters[pick % 4].name));
        if (pick / 4 != frame.roster_page) continue;
        auto& card = frame.cards[pick % 4];
        const int index = card.badge_count++;
        card.badges[index] = {
            {card.bounds.x + 4 + index % 2 * 72, card.bounds.y + 53 + index / 2 * 9, 70, 8},
            "P" + std::to_string(i+1) + " · " + (*seat.team == Side::Left ? "PURPLE" : "GREEN"),
            *seat.team, seat.locked};
    }
    return frame;
}

}
