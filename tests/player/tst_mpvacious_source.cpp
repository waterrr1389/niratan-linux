// SPDX-License-Identifier: GPL-3.0-or-later
//
// Tests for the mpvacious MiscInfo text of a video card, following the
// mpvacious fork at subs2srs b926c18: helpers.lua (remove_extension,
// remove_common_resolutions, get_episode_number, remove_text_in_brackets,
// remove_leading_trailing_spaces, remove_leading_trailing_dashes,
// human_readable_time) and anki/note_exporter.lua (substitute_fmt and its
// tag_format) under the subs2srs.conf options the module reproduces. The
// expected values were computed by running those Lua functions under LuaJIT,
// the Lua mpv links; the bracket fallback is this module's own rule on top
// of the Lua title.

#include "services/player/mpvacious_source.h"

#include <QString>
#include <QTest>

#include <optional>
#include <string>

using namespace niratan::player;
namespace mv = niratan::player::mpvacious;

namespace {

QString q(const std::string& value) {
    return QString::fromStdString(value);
}

std::optional<mv::Episode> episode(std::size_t keep, const char* number) {
    return mv::Episode{keep, number};
}

// The tag_format result as "title | episode".
QString tag(const char* file_name) {
    const mv::Tag result = mv::tag_format(file_name);
    return q(result.title + " | " + result.episode);
}

constexpr const char* owner_name =
    "[Gekijouban Soushuuhen Girls Band Cry][01][JPN][BDRIP][1080P][H264_FLAC_DTS-HDMA].mkv";

}  // namespace

class MpvaciousSourceTest : public QObject {
    Q_OBJECT

   private slots:
    void removeExtension_dropsTheLastWordSuffix();
    void removeCommonResolutions_lowercaseThenEmptyPairs();
    void episodeNumber_searchesTheReversedNameInPatternOrder();
    void episodeNumber_absent();
    void tagFormat_cutsBeforeTheEpisode();
    void removeTextInBrackets_balancedAndFullWidth();
    void tidy_trimsAndJoinsWithUnderscores();
    void timeText_followsHumanReadableTime();
    void source_assemblesAndTrims();
    void title_fallsBackToTheFirstBracketGroup();
    void title_keepsTheLuaTitleOtherwise();
};

void MpvaciousSourceTest::removeExtension_dropsTheLastWordSuffix() {
    QCOMPARE(q(mv::remove_extension("Example Episode-165.mp4")),
             QStringLiteral("Example Episode-165"));
    QCOMPARE(q(mv::remove_extension("Title.v2.mkv")), QStringLiteral("Title.v2"));
    QCOMPARE(q(mv::remove_extension("Example Series 12.MKV")), QStringLiteral("Example Series 12"));
    QCOMPARE(q(mv::remove_extension("a.mkv.part")), QStringLiteral("a.mkv"));
    QCOMPARE(q(mv::remove_extension("Movie")), QStringLiteral("Movie"));
    QCOMPARE(q(mv::remove_extension("Movie.")), QStringLiteral("Movie."));
    QCOMPARE(q(mv::remove_extension("a.mkv ")), QStringLiteral("a.mkv "));
    QCOMPARE(q(mv::remove_extension("名前.日本")), QStringLiteral("名前.日本"));
}

void MpvaciousSourceTest::removeCommonResolutions_lowercaseThenEmptyPairs() {
    QCOMPARE(q(mv::remove_common_resolutions("Sono Bisque Doll wa Koi wo Suru - 01 (1080p)")),
             QStringLiteral("Sono Bisque Doll wa Koi wo Suru - 01 "));
    QCOMPARE(q(mv::remove_common_resolutions("Example_Series_04_1080p")),
             QStringLiteral("Example_Series_04_"));
    QCOMPARE(q(mv::remove_common_resolutions("x[1080P]")), QStringLiteral("x[1080P]"));
    QCOMPARE(q(mv::remove_common_resolutions("Show [2160p][480p] (720p 576p)")),
             QStringLiteral("Show  ( )"));
    QCOMPARE(q(mv::remove_common_resolutions("A(720p)[]B")), QStringLiteral("AB"));
    QCOMPARE(q(mv::remove_common_resolutions("A()B[]")), QStringLiteral("AB"));
}

void MpvaciousSourceTest::episodeNumber_searchesTheReversedNameInPatternOrder() {
    QCOMPARE(mv::episode_number("Example Series S01E01 [94Z295D1]"), episode(18, "01"));
    QCOMPARE(mv::episode_number("Example Series S01E01"), episode(18, "01"));
    QCOMPARE(mv::episode_number("Example Series (12)"), episode(15, "12"));
    QCOMPARE(mv::episode_number("Example Series [01]"), episode(15, "01"));
    QCOMPARE(mv::episode_number("Example Series 124 [ 10-bit]"), episode(14, "124"));
    QCOMPARE(mv::episode_number("Example Series 124"), episode(14, "124"));
    QCOMPARE(mv::episode_number("Example_Series_04_"), episode(14, "04"));
    QCOMPARE(mv::episode_number("Example Episode-165"), episode(8, "165"));
    QCOMPARE(mv::episode_number("Show ep 7 "), episode(7, "7"));
    QCOMPARE(mv::episode_number("[Gekijouban Soushuuhen Girls Band Cry][01][JPN][BDRIP][1080P]"
                                "[H264_FLAC_DTS-HDMA]"),
             episode(38, "01"));
    QCOMPARE(mv::episode_number("葬送のフリーレン 12"), episode(24, "12"));
    // The E pattern comes first, so it wins over the trailing number.
    QCOMPARE(mv::episode_number("Show E05 03"), episode(5, "05"));
    // The whitespace pattern comes before the end-of-name pattern.
    QCOMPARE(mv::episode_number("Show 2 - 13"), episode(4, "2"));
}

void MpvaciousSourceTest::episodeNumber_absent() {
    QCOMPARE(mv::episode_number("Some Movie (2019)"), std::optional<mv::Episode>{});
    QCOMPARE(mv::episode_number("Show 1234"), std::optional<mv::Episode>{});
    QCOMPARE(mv::episode_number("Movie"), std::optional<mv::Episode>{});
    QCOMPARE(mv::episode_number(""), std::optional<mv::Episode>{});
}

void MpvaciousSourceTest::tagFormat_cutsBeforeTheEpisode() {
    QCOMPARE(tag("Sono Bisque Doll wa Koi wo Suru - 01 (1080p).mkv"),
             QStringLiteral("Sono_Bisque_Doll_wa_Koi_wo_Suru | 01"));
    QCOMPARE(tag("Sono Bisque Doll wa Koi wo Suru - 01.mkv"),
             QStringLiteral("Sono_Bisque_Doll_wa_Koi_wo_Suru | 01"));
    QCOMPARE(tag(owner_name), QStringLiteral(" | 01"));
    QCOMPARE(tag("Example Series S01E01 [94Z295D1].mkv"),
             QStringLiteral("Example_Series_S01 | 01"));
    QCOMPARE(tag("Example Series 124 [1080p 10-bit].mkv"), QStringLiteral("Example_Series | 124"));
    QCOMPARE(tag("Example_Series_04_1080p.mkv"), QStringLiteral("Example_Series | 04"));
    QCOMPARE(tag("Example Episode-165.mp4"), QStringLiteral("Example | 165"));
    QCOMPARE(tag("Some Movie (2019).mkv"), QStringLiteral("Some_Movie_(2019) | "));
    QCOMPARE(tag("Title.v2.mkv"), QStringLiteral("Title.v2 | "));
    QCOMPARE(tag("【字幕組】Spy Family - 05 【1080P】.mkv"), QStringLiteral("Spy_Family | 05"));
    QCOMPARE(tag("葬送のフリーレン 12.mkv"), QStringLiteral("葬送のフリーレン | 12"));
    QCOMPARE(tag("[SubsPlease] Frieren - 12 (1080p) [ABCD1234].mkv"),
             QStringLiteral("Frieren | 12"));
    QCOMPARE(tag("[Group] ~ - 01.mkv"), QStringLiteral("~ | 01"));
    QCOMPARE(tag(""), QStringLiteral(" | "));
}

void MpvaciousSourceTest::removeTextInBrackets_balancedAndFullWidth() {
    QCOMPARE(q(mv::remove_text_in_brackets("a[b[c]d]e")), QStringLiteral("ae"));
    QCOMPARE(q(mv::remove_text_in_brackets("a[b")), QStringLiteral("a[b"));
    QCOMPARE(q(mv::remove_text_in_brackets("a]b[c")), QStringLiteral("a]b[c"));
    QCOMPARE(q(mv::remove_text_in_brackets("【x】y【z】")), QStringLiteral("y"));
    QCOMPARE(q(mv::remove_text_in_brackets("【a【b】c】")), QStringLiteral("c】"));
    QCOMPARE(q(mv::remove_text_in_brackets("[【]】x")), QStringLiteral("】x"));
    QCOMPARE(q(mv::remove_text_in_brackets("【a")), QStringLiteral("【a"));
}

void MpvaciousSourceTest::tidy_trimsAndJoinsWithUnderscores() {
    QCOMPARE(q(mv::tidy("  Sono Bisque Doll wa Koi wo Suru - ")),
             QStringLiteral("Sono_Bisque_Doll_wa_Koi_wo_Suru"));
    QCOMPARE(q(mv::tidy("A - B")), QStringLiteral("A_B"));
    QCOMPARE(q(mv::tidy("A_-_-_B")), QStringLiteral("A_-_B"));
    QCOMPARE(q(mv::tidy("\tA B\n")), QStringLiteral("A_B"));
    QCOMPARE(q(mv::tidy("-_Title_-")), QStringLiteral("Title"));
    QCOMPARE(q(mv::tidy("--")), QString());
    QCOMPARE(q(mv::tidy("　A　")), QStringLiteral("　A　"));
}

void MpvaciousSourceTest::timeText_followsHumanReadableTime() {
    QCOMPARE(q(mv::time_text(0.0)), QStringLiteral("00m00s000ms"));
    QCOMPARE(q(mv::time_text(395.478)), QStringLiteral("06m35s478ms"));
    QCOMPARE(q(mv::time_text(3725.5)), QStringLiteral("1h02m05s500ms"));
    QCOMPARE(q(mv::time_text(3600.0)), QStringLiteral("1h00m00s000ms"));
    QCOMPARE(q(mv::time_text(360000.0)), QStringLiteral("100h00m00s000ms"));
    QCOMPARE(q(mv::time_text(59.9999)), QStringLiteral("00m59s999ms"));
    QCOMPARE(q(mv::time_text(0.001)), QStringLiteral("00m00s001ms"));
    QCOMPARE(q(mv::time_text(1.0005)), QStringLiteral("00m01s000ms"));
    QCOMPARE(q(mv::time_text(86399.999)), QStringLiteral("23h59m59s999ms"));
    QCOMPARE(q(mv::time_text(-1.0)), QStringLiteral("empty"));
    QCOMPARE(q(mv::time_text(std::nullopt)), QStringLiteral("empty"));
}

void MpvaciousSourceTest::source_assemblesAndTrims() {
    QCOMPARE(q(mpvacious_source("Sono Bisque Doll wa Koi wo Suru - 01 (1080p).mkv", 395.478)),
             QStringLiteral("Sono_Bisque_Doll_wa_Koi_wo_Suru EP01 (06m35s478ms)"));
    QCOMPARE(q(mpvacious_source("Example Series S01E01 [94Z295D1].mkv", 0.0)),
             QStringLiteral("Example_Series_S01 EP01 (00m00s000ms)"));
    QCOMPARE(q(mpvacious_source("Example_Series_04_1080p.mkv", 3725.5)),
             QStringLiteral("Example_Series EP04 (1h02m05s500ms)"));
    QCOMPARE(q(mpvacious_source("Example Episode-165.mp4", 395.478)),
             QStringLiteral("Example EP165 (06m35s478ms)"));
    QCOMPARE(q(mpvacious_source("Some Movie (2019).mkv", 395.478)),
             QStringLiteral("Some_Movie_(2019) EP (06m35s478ms)"));
    QCOMPARE(q(mpvacious_source("Movie.mkv", std::nullopt)), QStringLiteral("Movie EP (empty)"));
    QCOMPARE(q(mpvacious_source("【字幕組】Spy Family - 05 【1080P】.mkv", 395.478)),
             QStringLiteral("Spy_Family EP05 (06m35s478ms)"));
    QCOMPARE(q(mpvacious_source("葬送のフリーレン 12.mkv", 395.478)),
             QStringLiteral("葬送のフリーレン EP12 (06m35s478ms)"));
    // An empty title leaves a leading space that the final trim removes.
    QCOMPARE(q(mpvacious_source("【Group】 - 05.mkv", 395.478)),
             QStringLiteral("EP05 (06m35s478ms)"));
    QCOMPARE(q(mpvacious_source("", 0.0)), QStringLiteral("EP (00m00s000ms)"));
}

void MpvaciousSourceTest::title_fallsBackToTheFirstBracketGroup() {
    QCOMPARE(q(mv::title(owner_name)), QStringLiteral("Gekijouban_Soushuuhen_Girls_Band_Cry"));
    QCOMPARE(q(mpvacious_source(owner_name, 395.478)),
             QStringLiteral("Gekijouban_Soushuuhen_Girls_Band_Cry EP01 (06m35s478ms)"));
    // A digits-only group is skipped.
    QCOMPARE(q(mv::title("[01][Some Group] Title.mkv")), QStringLiteral("Some_Group"));
    // The group content goes through the same tidy.
    QCOMPARE(q(mv::title("[01][ Some - Group ] - 01.mkv")), QStringLiteral("Some_Group"));
    // A punctuation-only title also falls back.
    QCOMPARE(q(mpvacious_source("[Group] ~ - 01.mkv", 0.0)),
             QStringLiteral("Group EP01 (00m00s000ms)"));
    QCOMPARE(q(mpvacious_source("[Group] 【字幕】 - 01.mkv", 0.0)),
             QStringLiteral("Group EP01 (00m00s000ms)"));
}

void MpvaciousSourceTest::title_keepsTheLuaTitleOtherwise() {
    QCOMPARE(q(mv::title("[SubsPlease] Frieren - 12 (1080p) [ABCD1234].mkv")),
             QStringLiteral("Frieren"));
    QCOMPARE(q(mv::title("葬送のフリーレン 12.mkv")), QStringLiteral("葬送のフリーレン"));
    // A non-ASCII title keeps the Lua title even when the name starts with "[".
    QCOMPARE(q(mv::title("[Group] 葬送のフリーレン - 12.mkv")), QStringLiteral("葬送のフリーレン"));
    QCOMPARE(q(mpvacious_source("[Group] 葬送のフリーレン - 12.mkv", 0.0)),
             QStringLiteral("葬送のフリーレン EP12 (00m00s000ms)"));
    QCOMPARE(q(mv::title("Sono Bisque Doll wa Koi wo Suru - 01.mkv")),
             QStringLiteral("Sono_Bisque_Doll_wa_Koi_wo_Suru"));
    // No group other than digits: the empty Lua title stands.
    QCOMPARE(q(mpvacious_source("[01].mkv", 395.478)), QStringLiteral("EP01 (06m35s478ms)"));
    // Not starting with "[": no fallback.
    QCOMPARE(q(mpvacious_source("【Group】 - 05.mkv", 0.0)), QStringLiteral("EP05 (00m00s000ms)"));
}

QTEST_APPLESS_MAIN(MpvaciousSourceTest)
#include "tst_mpvacious_source.moc"
