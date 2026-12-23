// SPDX-License-Identifier: GPL-3.0-or-later
//
// Whole layouts, as they lie on a disk and on a subtitle site: videos with
// their folders, the names of the entry in use, and its files. Each row says
// what each video is given for certain, which is both what a season ticks and
// what the single search calls the best match.
//
// Whenever names leave a doubt nothing may be certain: a tick lost is
// acceptable, a wrong one is not. A new pattern belongs in this table first.

#include "services/subtitles/season_plan.h"
#include "services/subtitles/subtitle_match.h"

#include <QMap>
#include <QTest>

using namespace niratan::subtitles;

namespace {

const auto kJa = QStringLiteral("ja");

struct Case {
    // Below the library's folder.
    QString video;
    // "file" is certain; "?file" is shown for the user to choose; "" is none.
    // "?" alone only says that nothing is certain.
    QString expected;
};

struct Layout {
    QString tag;
    QStringList entry;
    // "pack.zip:folder/file" lies in a pack.
    QStringList files;
    QList<Case> videos;
};

QList<Case> numbered(const QString& video, const QString& file, int from, int to, int shift = 0) {
    QList<Case> cases;
    for (int episode = from; episode <= to; ++episode) {
        cases.append({video.arg(episode, 2, 10, QChar(u'0')),
                      file.isEmpty() ? file : file.arg(episode + shift, 2, 10, QChar(u'0'))});
    }
    return cases;
}

QStringList names(const QString& pattern, int from, int to) {
    QStringList result;
    for (int episode = from; episode <= to; ++episode) {
        result.append(pattern.arg(episode, 2, 10, QChar(u'0')));
    }
    return result;
}

const QList<Layout>& layouts() {
    static const QStringList show{"Show"};
    static const QStringList frieren{"Sousou no Frieren", "Frieren: Beyond Journey's End",
                                     "葬送のフリーレン"};
    static const QStringList takagi{"Karakai Jouzu no Takagi-san", "Teasing Master Takagi-san",
                                    "からかい上手の高木さん"};
    static const QStringList takagi2{"Karakai Jouzu no Takagi-san 2",
                                     "Teasing Master Takagi-san Season 2",
                                     "からかい上手の高木さん 第2期"};
    static const QList<Layout> all{
        // --- the first review
        {"season and episode",
         {"Show 2nd Season"},
         {"Show.S01E05.ja.srt", "Show.S02E05.ja.srt"},
         {{"Show S2 - 05.mkv", "Show.S02E05.ja.srt"}}},
        {"season with a dash",
         {"Show 2nd Season"},
         {"Show S1 - 05.ja.srt", "Show S2 - 05.ja.srt"},
         {{"Show S2 - 05.mkv", "Show S2 - 05.ja.srt"}}},
        {"half beside whole",
         show,
         {"Show - 05.5.ja.srt", "Show - 05.ja.srt"},
         {{"Show - 05.mkv", "Show - 05.ja.srt"}, {"Show - 05.5.mkv", "Show - 05.5.ja.srt"}}},
        {"OVA of the same number",
         show,
         {"Show - OVA 05.ja.srt", "Show - 05.ass"},
         {{"Show - 05.mkv", "?Show - 05.ass"}}},
        {"later season for a video without one",
         show,
         {"Show.S02E05.ja.srt"},
         {{"Show - 05.mkv", ""}}},
        {"half with a season", show, {"Show.S01E05.5.ja.srt"}, {{"Show.S01E05.mkv", ""}}},
        {"extras",
         show,
         {"Show.S00E05.ja.srt", "Show SP05.ja.srt", "Show NCOP 05.ja.srt",
          "Show Special 05.ja.srt"},
         {{"Show.S01E05.mkv", ""}}},
        {"OVA against OVA",
         {"Show OVA", "Show"},
         {"Show - 02.ja.srt", "Show OVA 02.ja.srt"},
         {{"Show OVA 02.mkv", "Show OVA 02.ja.srt"}}},
        {"OVA against creditless", show, {"Show NCED 02.ja.srt"}, {{"Show OVA 02.mkv", ""}}},
        {"folders of a pack",
         {"Show 2nd Season"},
         {"Show.zip:Season 1/01.ja.srt", "Show.zip:Season 2/01.ja.srt"},
         {{"Show S2 - 01.mkv", "Show.zip:Season 2/01.ja.srt"}}},
        {"folders of a pack, season not stated",
         show,
         {"Show.zip:Season 1/01.ja.srt", "Show.zip:Season 2/01.ja.srt"},
         {{"Show - 01.mkv", "?"}}},
        {"numbered on from the season before",
         {"Show 2nd Season"},
         {"Show - 13.ja.srt", "Show - 14.ja.srt"},
         {{"Show S2 - 13.mkv", "?Show - 13.ja.srt"}, {"Show S2 - 01.mkv", ""}}},

        // --- the second review
        {"season folders, first season's entry",
         show,
         names("Show - %1.ja.srt", 1, 2),
         {{"Show/Season 1/Show - 01.mkv", "Show - 01.ja.srt"},
          {"Show/Season 1/Show - 02.mkv", "Show - 02.ja.srt"},
          {"Show/Season 2/Show - 01.mkv", "?"},
          {"Show/Season 2/Show - 02.mkv", "?"}}},
        {"season folders, second season's entry",
         {"Show 2nd Season"},
         names("Show - %1.ja.srt", 1, 2),
         {{"Show/Season 1/Show - 01.mkv", "?"},
          {"Show/Season 2/Show - 01.mkv", "Show - 01.ja.srt"},
          {"Show/Season 2/Show - 02.mkv", "Show - 02.ja.srt"}}},
        {"season in the name, first season's entry",
         show,
         {"Show - 01.ja.srt"},
         {{"Show S2 - 01.mkv", "?"}}},
        {"folders of specials",
         show,
         {"Show - 01.ja.srt"},
         {{"Show/Specials/Show - 01.mkv", ""},
          {"Show/Season 00/Show - 01.mkv", ""},
          {"Show/OVA/01.mkv", ""},
          {"Show/NCOP/Show - 01.mkv", ""},
          {"Show/Season 1/Specials/Show - 01.mkv", ""},
          {"Show/特典/Show - 01.mkv", ""},
          {"Show/Extras/Show - 01.mkv", ""},
          {"Show/Show - 01.mkv", "Show - 01.ja.srt"}}},
        {"title with a half in it",
         {"2.5 Jigen no Ririsa"},
         names("2.5 Jigen no Ririsa - %1.ja.srt", 1, 5),
         numbered("2.5 Jigen no Ririsa - %1.mkv", "2.5 Jigen no Ririsa - %1.ja.srt", 1, 5)},
        {"title with a half in it, scene",
         {"2.5 Jigen no Ririsa"},
         names("2.5.Jigen.no.Ririsa.S01E%1.WEBRip.ja.srt", 1, 5),
         numbered("2.5.Jigen.no.Ririsa.S01E%1.1080p.mkv",
                  "2.5.Jigen.no.Ririsa.S01E%1.WEBRip.ja.srt", 1, 5)},
        {"halves written otherwise",
         show,
         {"Show [05.5].ja.srt", "Show - 05.5v2.ja.srt", "[A] Show 05.5 [1080p].ja.srt",
          "Show E05.5.ja.srt", "Show 第05.5話.ja.srt"},
         {{"Show - 05.mkv", ""}}},
        {"Persona 5 the Animation",
         {"Persona 5 the Animation"},
         {"Persona.5.the.Animation.S01E03.ja.srt"},
         {{"Persona 5 the Animation - 03.mkv", "Persona.5.the.Animation.S01E03.ja.srt"}}},
        {"Persona 5 short",
         {"Persona 5 the Animation"},
         {"[X] Persona 5 - 03.ja.srt"},
         {{"Persona 5 the Animation - 03.mkv", "?[X] Persona 5 - 03.ja.srt"}}},
        {"Persona 5 short video",
         {"Persona 5 the Animation"},
         {"Persona.5.the.Animation.S01E03.ja.srt"},
         {{"Persona 5 - 03.mkv", "Persona.5.the.Animation.S01E03.ja.srt"}}},
        {"Mob Psycho 100",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 - 05.ja.srt"},
         {{"[A] Mob Psycho 100 - 05.mkv", "Mob Psycho 100 - 05.ja.srt"}}},
        {"86", {"86"}, {"86 - 05.ja.srt"}, {{"86 - 05.mkv", "86 - 05.ja.srt"}}},
        {"Steins;Gate 0",
         {"Steins;Gate 0"},
         {"Steins;Gate 0 - 05.ja.srt", "Steins;Gate - 05.ja.srt"},
         {{"[A] Steins;Gate 0 - 05.mkv", "Steins;Gate 0 - 05.ja.srt"}}},
        {"22-7",
         {"22/7"},
         {"[A] 22-7 - 05.ja.srt", "[A] 22-7 - 07.ja.srt"},
         {{"[A] 22-7 - 05.mkv", "[A] 22-7 - 05.ja.srt"}}},
        {"second cour",
         {"Show 2nd Cour"},
         {"Show - 05.ja.srt"},
         {{"Show - 05.mkv", "?Show - 05.ja.srt"}}},
        {"part two",
         {"Show Part 2"},
         {"Show Part 2 - 01.ja.srt", "Show - 01.ja.srt"},
         {{"Show - 01.mkv", "?"}}},
        {"folder with year and resolution",
         show,
         {"Show - 05.ja.srt"},
         {{"Show (2019) [1080p]/Show - 05.mkv", "Show - 05.ja.srt"}}},
        {"number alone in such a folder",
         show,
         {"Show - 05.ja.srt"},
         {{"Show (2019) [1080p]/05.mkv", "Show - 05.ja.srt"}}},

        // --- fansub, web and disc releases
        {"fansub names",
         frieren,
         {"[Nekomoe kissaten] Sousou no Frieren [05][1080p][JPN].ass"},
         {{"[SubsPlease] Sousou no Frieren - 05 (1080p) [0ABC1234].mkv",
           "[Nekomoe kissaten] Sousou no Frieren [05][1080p][JPN].ass"}}},
        {"web names in Japanese",
         frieren,
         {"葬送のフリーレン.S01E05.死者の幻影.WEBRip.Netflix.ja[cc].srt",
          "葬送のフリーレン.S01E06.村の英雄.WEBRip.Netflix.ja[cc].srt"},
         {{"[SubsPlease] Sousou no Frieren - 05 (1080p).mkv",
           "葬送のフリーレン.S01E05.死者の幻影.WEBRip.Netflix.ja[cc].srt"}}},
        {"English web name",
         frieren,
         {"Frieren.Beyond.Journeys.End.S01E05.1080p.WEB-DL.ja.srt"},
         {{"Frieren Beyond Journey's End S01E05.mkv",
           "Frieren.Beyond.Journeys.End.S01E05.1080p.WEB-DL.ja.srt"}}},
        {"Japanese episode numbers",
         frieren,
         {"葬送のフリーレン 第05話.ja.srt"},
         {{"葬送のフリーレン 第05話 「死者の幻影」.mkv", "葬送のフリーレン 第05話.ja.srt"}}},
        {"disc names",
         {"K-ON!"},
         {"[VCB-Studio] K-ON! [05][Ma10p_1080p][x265_flac].ja.ass"},
         {{"[VCB-Studio] K-ON! [05][Ma10p_1080p][x265_flac].mkv",
           "[VCB-Studio] K-ON! [05][Ma10p_1080p][x265_flac].ja.ass"}}},
        {"second version",
         show,
         {"[A] Show - 05v2 [720p].ja.srt"},
         {{"[B] Show - 05.mkv", "[A] Show - 05v2 [720p].ja.srt"}}},
        {"four digits",
         {"One Piece"},
         {"One Piece - 1071.ja.srt", "One Piece - 107.ja.srt"},
         {{"[SubsPlease] One Piece - 1071 (1080p).mkv", "One Piece - 1071.ja.srt"}}},
        {"title in the file name after the number",
         show,
         {"Show - 05 - The Return.ja.srt"},
         {{"Show - 05.mkv", "Show - 05 - The Return.ja.srt"}}},
        {"number alone in a folder of the show",
         show,
         {"05.ja.srt"},
         {{"Show/05.mkv", "05.ja.srt"}}},
        {"another work's file in the entry",
         {"Show"},
         {"Other Show - 05.ja.srt"},
         {{"Show - 05.mkv", "?Other Show - 05.ja.srt"}}},
        {"a short of the show",
         {"Show"},
         {"Show Mini - 05.ja.srt", "Show Recap 05.ja.srt"},
         {{"Show - 05.mkv", "?"}}},
        {"preview and menu",
         show,
         {"Show PV 05.ja.srt", "Show Menu 05.ja.srt"},
         {{"Show - 05.mkv", "?"}}},
        {"two shows by year",
         {"Fruits Basket"},
         {"Fruits Basket (2001) - 05.ja.srt"},
         {{"Fruits Basket (2019) - 05.mkv", "?Fruits Basket (2001) - 05.ja.srt"}}},

        // --- seasons
        {"second season by number",
         takagi2,
         {"からかい上手の高木さん２.S02E03.WEBRip.Netflix.ja[cc].srt", "Takagi-san - 03.ja.srt"},
         {{"[A] Karakai Jouzu no Takagi-san 2 - 03.mkv",
           "からかい上手の高木さん２.S02E03.WEBRip.Netflix.ja[cc].srt"}}},
        {"second season, scene",
         takagi2,
         {"Karakai.Jouzu.no.Takagi-san.S02E03.ja.srt"},
         {{"[A] Karakai Jouzu no Takagi-san 2 - 03.mkv",
           "Karakai.Jouzu.no.Takagi-san.S02E03.ja.srt"}}},
        {"second season's number for the first",
         takagi,
         {"Karakai Jouzu no Takagi-san 2 - 03.ja.srt"},
         {{"Karakai Jouzu no Takagi-san - 03.mkv", "?"}}},
        {"files without a season in its own entry", takagi2,
         names("[A] Karakai Jouzu no Takagi-san - %1.ja.srt", 1, 12),
         numbered("Takagi/Karakai Jouzu no Takagi-san S2 - %1.mkv",
                  "[A] Karakai Jouzu no Takagi-san - %1.ja.srt", 1, 12)},
        {"absolute numbers in the second entry", takagi2,
         names("[A] Karakai Jouzu no Takagi-san - %1.ja.srt", 13, 24),
         numbered("Karakai Jouzu no Takagi-san S2 - %1.mkv", "", 1, 12)},
        {"absolute videos and files",
         {"Show"},
         names("Show - %1.ja.srt", 13, 24),
         numbered("Show - %1.mkv", "Show - %1.ja.srt", 13, 24)},
        {"season words in Japanese",
         {"ショー 第二期"},
         {"ショー 第1期 第05話.ja.srt", "ショー 第2期 第05話.ja.srt"},
         {{"ショー 第二期 第05話.mkv", "ショー 第2期 第05話.ja.srt"}}},
        {"all seasons in one entry",
         show,
         {"Show.S01E01.ja.srt", "Show.S02E01.ja.srt", "Show.S03E01.ja.srt"},
         {{"Show/Season 1/Show S01E01.mkv", "Show.S01E01.ja.srt"},
          {"Show/Season 2/Show S02E01.mkv", "Show.S02E01.ja.srt"},
          {"Show/Season 3/E01.mkv", "Show.S03E01.ja.srt"},
          {"Show/Season 4/E01.mkv", ""}}},
        {"a later season by a Roman number",
         {"Show II"},
         {"Show - 01.ja.srt", "Show II - 01.ja.srt"},
         {{"Show - 01.mkv", "?"}, {"Show II - 01.mkv", "Show II - 01.ja.srt"}}},
        {"a final season",
         {"Show The Final Season"},
         {"Show - 01.ja.srt"},
         {{"Show - 01.mkv", "?Show - 01.ja.srt"}}},
        {"first season stated on one side",
         show,
         {"Show.S01E05.ja.srt"},
         {{"Show - 05.mkv", "Show.S01E05.ja.srt"}}},
        {"one episode twice",
         show,
         {"Show - 05.ja.srt"},
         {{"Show/Show - 05.mkv", "?"}, {"Show/Show - 05v2.mkv", "?"}}},
        {"ordinal season folder",
         {"Show 3rd Season"},
         {"Show 3rd Season - 05.ja.srt"},
         {{"Show 3rd Season/05.mkv", "Show 3rd Season - 05.ja.srt"}}},
        {"season and extras folders",
         {"Show 2nd Season"},
         {"Show S02E01.ja.srt"},
         {{"Show/Season 2/Specials/Show - 01.mkv", ""},
          {"Show/Season 2/Show - 01.mkv", "Show S02E01.ja.srt"}}},

        // --- films, specials and titles with numbers
        {"film",
         {"Koe no Katachi", "A Silent Voice", "聲の形"},
         {"聲の形.WEBRip.Netflix.ja[cc].srt"},
         {{"Koe no Katachi (2016) [BD 1080p].mkv", "聲の形.WEBRip.Netflix.ja[cc].srt"}}},
        {"film against episodes", show, {"Show - 01.ja.srt"}, {{"Show Movie.mkv", "?"}}},
        {"film of the show",
         {"Show Movie", "Show"},
         {"Show Movie.ja.srt", "Show - 01.ja.srt"},
         {{"Show Movie.mkv", "Show Movie.ja.srt"}}},
        {"film without its own name in the file",
         {"Show Movie"},
         {"Japanese.ja.srt"},
         {{"Show Movie.mkv", "?Japanese.ja.srt"}}},
        {"special against special",
         show,
         {"Show.S00E01.ja.srt", "Show.S01E01.ja.srt"},
         {{"Show/Season 00/Show S00E01.mkv", "Show.S00E01.ja.srt"},
          {"Show/Season 1/Show S01E01.mkv", "Show.S01E01.ja.srt"}}},
        {"title that ends in a number",
         {"Final Fantasy 7"},
         {"Final Fantasy 7 - 03.ja.srt"},
         {{"Final Fantasy 7 - 03.mkv", "Final Fantasy 7 - 03.ja.srt"}}},
        {"title that begins with a number",
         {"3-gatsu no Lion", "March Comes in Like a Lion"},
         {"3-gatsu no Lion - 05.ja.srt"},
         {{"[A] 3-gatsu no Lion - 05.mkv", "3-gatsu no Lion - 05.ja.srt"}}},
        {"number and season",
         {"86 Part 2", "86 2nd Season"},
         {"86 2nd Season - 05.ja.srt"},
         {{"86 2nd Season - 05.mkv", "86 2nd Season - 05.ja.srt"}}},
        {"title with a year",
         {"2020 Nihon Chinbotsu"},
         {"2020 Nihon Chinbotsu - 05.ja.srt"},
         {{"2020 Nihon Chinbotsu - 05.mkv", "2020 Nihon Chinbotsu - 05.ja.srt"}}},

        // --- languages
        {"unmarked", show, {"Show - 05.srt"}, {{"Show - 05.mkv", "?Show - 05.srt"}}},
        {"bilingual",
         show,
         {"Show - 05 [CHS_JP].ass"},
         {{"Show - 05.mkv", "?Show - 05 [CHS_JP].ass"}}},
        {"another language", show, {"Show - 05.en.srt"}, {{"Show - 05.mkv", ""}}},
        {"signs only",
         show,
         {"Show - 05.ja.forced.srt"},
         {{"Show - 05.mkv", "?Show - 05.ja.forced.srt"}}},
        {"signs and songs",
         show,
         {"Show - 05 [Signs & Songs].ja.ass"},
         {{"Show - 05.mkv", "?Show - 05 [Signs & Songs].ja.ass"}}},
        {"marked beats unmarked",
         show,
         {"[A] Show - 05.srt", "[B] Show - 05.ja.srt"},
         {{"Show - 05.mkv", "[B] Show - 05.ja.srt"}}},

        // --- ranges, packs and duplicates
        {"two episodes in one file",
         show,
         {"Show - 05-06.ja.srt"},
         {{"Show - 05.mkv", "?"}, {"Show - 06.mkv", "?"}}},
        {"pack without folders",
         show,
         {"Show (01-02).zip:01.ja.srt", "Show (01-02).zip:02.ja.srt"},
         numbered("Show - %1.mkv", "Show (01-02).zip:%1.ja.srt", 1, 2)},
        {"pack by groups",
         show,
         {"a.zip:A/Show - 01.ja.srt", "a.zip:B/Show - 01.ja.srt"},
         {{"Show - 01.mkv", "?"}}},
        {"pack with specials",
         show,
         {"a.zip:Show/01.ja.srt", "a.zip:Show/SP/01.ja.srt"},
         {{"Show - 01.mkv", "a.zip:Show/01.ja.srt"}}},
        {"pack of the wrong season",
         {"Show 2nd Season"},
         {"a.zip:Show S1/01.ja.srt"},
         {{"Show S2 - 01.mkv", ""}}},
        {"no number in the video", show, {"Show - 01.ja.srt"}, {{"Show Opening.mkv", "?"}}},

        // --- the third review: what the pack calls itself
        {"pack of another season by its name",
         show,
         {"Show S2 (01-12).zip:01.ja.srt"},
         {{"Show - 01.mkv", ""}}},
        {"pack of OVAs by its name",
         show,
         {"Show OVA.zip:Show - 01.ja.srt"},
         {{"Show - 01.mkv", "?"}}},
        {"pack of OVAs, number alone", show, {"Show OVA.zip:01.ja.srt"}, {{"Show - 01.mkv", "?"}}},
        {"pack of OVAs with a folder",
         show,
         {"Show OVA.zip:Show/01.ja.srt"},
         {{"Show - 01.mkv", "?"}}},
        {"pack of another show", show, {"Other Show.zip:01.ja.srt"}, {{"Show - 01.mkv", "?"}}},
        {"pack of a later part", show, {"Show II.zip:Show/01.ja.srt"}, {{"Show - 01.mkv", "?"}}},
        {"pack of the season by its name",
         {"Show 2nd Season"},
         {"Show S2 (01-12).zip:01.ja.srt"},
         {{"Show S2 - 01.mkv", "Show S2 (01-12).zip:01.ja.srt"}}},
        {"pack of films", show, {"Show.zip:Movies/Show - 01.ja.srt"}, {{"Show - 01.mkv", "?"}}},

        // --- folders that call themselves more than the title
        {"folder of a later part",
         show,
         {"Show - 05.ja.srt"},
         {{"Show II/Show - 05.mkv", "?Show - 05.ja.srt"}}},
        {"folder of a later part above a season",
         show,
         {"Show - 05.ja.srt"},
         {{"Show II/Season 1/Show - 05.mkv", "?Show - 05.ja.srt"}}},
        {"folder with a number",
         show,
         {"Show - 05.ja.srt"},
         {{"Show 2/Show - 05.mkv", "?Show - 05.ja.srt"}}},
        {"folder that is a number", show, {"Show - 05.ja.srt"}, {{"Show/2/Show - 05.mkv", "?"}}},
        {"folder of OVAs", show, {"Show - 05.ja.srt"}, {{"Show OVA/Show - 05.mkv", "?"}}},
        {"folder of a bonus", show, {"Show - 05.ja.srt"}, {{"Show/Bonus/Show - 05.mkv", "?"}}},
        {"folder of films", show, {"Show - 05.ja.srt"}, {{"Show/Movies/Show - 05.mkv", "?"}}},
        {"folder of the title that is a number",
         {"86"},
         {"86 - 05.ja.srt"},
         {{"86/86 - 05.mkv", "86 - 05.ja.srt"}}},
        {"folder with details",
         show,
         {"Show - 05.ja.srt"},
         {{"[A] Show (01-12) [BD 1080p]/Show - 05.mkv", "Show - 05.ja.srt"}}},

        // --- two numbers side by side
        {"season and episode without a dash",
         takagi,
         {"Karakai Jouzu no Takagi-san - 02.ja.srt", "Karakai Jouzu no Takagi-san - 05.ja.srt"},
         {{"Karakai Jouzu no Takagi-san 2 05.mkv", "?"}}},
        {"title's number and episode",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 - 01.ja.srt", "Mob Psycho 100 - 05.ja.srt"},
         {{"Mob Psycho 100 05.mkv", "?"}}},
        {"title's number and episode, second version",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 - 01.ja.srt", "Mob Psycho 100 - 05.ja.srt"},
         {{"Mob Psycho 100 05v2.mkv", "?"}}},
        {"title's number and episode, dots",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 - 05.ja.srt"},
         {{"Mob.Psycho.100.05.1080p.mkv", "?"}}},
        {"title's number and episode in both",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 01.ja.srt", "Mob Psycho 100 05.ja.srt"},
         {{"Mob Psycho 100 05.mkv", "?"}}},
        {"two numbers in the file",
         {"Mob Psycho 100"},
         {"Mob Psycho 100 05.ja.srt"},
         {{"Mob Psycho 100 - 05.mkv", "?"}}},

        // --- what follows the number
        {"tags after the number",
         show,
         {"Show - 05 [OVA].ja.srt", "Show - 05 SP.ja.srt", "Show - 05 Signs.ja.srt",
          "Show 第05話 予告.ja.srt", "Show - 05 [Commentary].ja.srt"},
         {{"Show - 05.mkv", "?"}}},
        {"two episodes joined",
         show,
         {"Show.S01E05E06.ja.srt", "Show.S01E05+06.ja.srt", "Show.S01E05a.ja.srt",
          "Show.S01E05 & 06.ja.srt"},
         {{"Show.S01E05.mkv", "?"}}},
        {"two episodes joined in the video",
         show,
         {"Show.S01E05.ja.srt"},
         {{"Show.S01E05E06.mkv", "?"}}},

        // --- the season only the entry knows
        {"later part whose entry states the season",
         {"Show II", "Show Season 2"},
         {"Show.S01E01.ja.srt", "Show.S02E01.ja.srt"},
         {{"Show II - 01.mkv", "Show.S02E01.ja.srt"}}},
        {"later part, first season's files",
         {"Show II", "Show Season 2"},
         {"Show.S01E01.ja.srt"},
         {{"Show II - 01.mkv", ""}}},
        {"part two is no season",
         {"Show Part 2", "Show"},
         {"Show.S02E01.ja.srt"},
         {{"Show Part 2 - 01.mkv", ""}}},
        {"year without brackets",
         {"Fruits Basket"},
         {"Fruits.Basket.2001.S01E05.ja.srt"},
         {{"Fruits Basket (2019) - 05.mkv", "?Fruits.Basket.2001.S01E05.ja.srt"}}},
        {"a whole season", show, names("[A] Show - %1 [1080p].ja.ass", 1, 26),
         numbered("[B] Show - %1 (BD 1080p).mkv", "[A] Show - %1 [1080p].ja.ass", 1, 26)},
    };
    return all;
}

QString full_name(const SeasonFile& file) {
    return file.pack.isEmpty() ? file.name : file.pack + u':' + file.name;
}

}  // namespace

class SubtitleLayoutsTest : public QObject {
    Q_OBJECT

   private slots:
    void a_layout_data() {
        QTest::addColumn<int>("index");
        for (int index = 0; index < layouts().size(); ++index) {
            QTest::newRow(qPrintable(layouts().at(index).tag)) << index;
        }
    }

    // As the season's view model does: the videos of one title at a time.
    void a_layout() {
        QFETCH(int, index);
        const Layout& layout = layouts().at(index);
        QList<SeasonFile> files;
        QMap<QString, QStringList> by_pack;
        for (const auto& name : layout.files) {
            const auto pack = name.contains(u':') ? name.section(u':', 0, 0) : QString();
            const auto file = pack.isEmpty() ? name : name.section(u':', 1);
            files.append(season_file(file, pack));
            // The panel puts the pack's name before its files' names.
            by_pack[pack].append(pack.isEmpty() ? file : pack.chopped(4) + u'/' + file);
        }
        QMap<QString, QList<Case>> groups;
        for (const auto& video : layout.videos) {
            groups[season_title("/v/" + video.video)].append(video);
        }
        for (const auto& group : groups) {
            QList<Wanted> wanted;
            for (const auto& video : group) {
                wanted.append(wanted_for("/v/" + video.video, kJa));
                know_entry(wanted.last(), layout.entry);
            }
            const auto plan = plan_season(wanted, files, {}, kJa, {});
            const bool shared = group.size() > 1 && wanted.at(0).episode == wanted.at(1).episode;
            for (qsizetype video = 0; video < group.size(); ++video) {
                const Case& expected = group.at(video);
                const bool doubt = expected.expected.startsWith(u'?');
                const QString certain = doubt ? QString() : expected.expected;
                const auto& planned = plan.videos.at(video);
                const QString given = planned.file ? full_name(files.at(*planned.file)) : QString();
                const auto message = [&](const QString& what, const QString& got) {
                    return (expected.video + ": " + what + " \"" + got + "\", expected \"" +
                            expected.expected + "\"")
                        .toUtf8();
                };
                const bool in_season = wanted.at(video).episode.has_value();
                QVERIFY2(!in_season || (planned.certain ? given : QString()) == certain,
                         message("ticked", planned.certain ? given : QString()).constData());
                if (in_season && expected.expected != "?") {
                    QVERIFY2(given == expected.expected.mid(doubt ? 1 : 0),
                             message("shown", given).constData());
                }
                // That two videos are the same is nothing it can know.
                if (shared) {
                    continue;
                }
                // The single search sees the entry's files or those of a pack.
                for (const auto& [pack, in_pack] : by_pack.asKeyValueRange()) {
                    const auto best = suggested_file(
                        in_pack, match_files(in_pack, wanted.at(video)), wanted.at(video));
                    QString shown;
                    if (best) {
                        shown = in_pack.at(*best);
                        if (!pack.isEmpty()) {
                            shown = pack + u':' + shown.mid(pack.size() - 3);
                        }
                    }
                    QVERIFY2(shown.isEmpty() || shown == certain,
                             message("best match", shown).constData());
                    QVERIFY2(certain.isEmpty() || !shown.isEmpty() || by_pack.size() > 1,
                             message("best match", shown).constData());
                }
            }
        }
    }
};

QTEST_GUILESS_MAIN(SubtitleLayoutsTest)
#include "tst_subtitle_layouts.moc"
