// SPDX-License-Identifier: GPL-3.0-or-later

#include "media_title.h"

#include <QFileInfo>
#include <QRegularExpression>

#include <string>

#include "services/player/mpvacious_source.h"

namespace niratan::jiten {
namespace {

const auto kIgnoreCase = QRegularExpression::CaseInsensitiveOption;

// Jiten lists a later season as "Title 2" and finds little under "Season 2",
// "2nd Season" or "第二期".
QString with_plain_season(QString title) {
    static const QRegularExpression season(
        QStringLiteral(R"([\s(\[]+(?|(?:S|Season\s*)0*(\d{1,2})|)"
                       R"((\d{1,2})(?:st|nd|rd|th)\s+Season)[)\]]?$)"),
        kIgnoreCase);
    static const QRegularExpression japanese(QStringLiteral("第([二三四五六七八九])期$"));
    // The first season goes by the title alone.
    static const QRegularExpression first(QStringLiteral(R"(\s*第[1一]期$)"));
    title.remove(first);
    if (const auto match = season.match(title); match.hasMatch()) {
        title.truncate(match.capturedStart());
        if (match.captured(1).toInt() > 1) {
            title += u' ' + match.captured(1);
        }
    } else if (const auto kanji = japanese.match(title); kanji.hasMatch()) {
        const auto number = QStringLiteral("二三四五六七八九").indexOf(kanji.captured(1)) + 2;
        title.replace(kanji.capturedStart(1), 1, QString::number(number));
    }
    return title;
}

QString without_release_details(QString title) {
    static const QRegularExpression details(
        QStringLiteral(
            R"([\s(\[]+((19|20)\d\d\b|(2160|1080|720|576|480)[pi]\b|Blu-?Ray\b|BD-?Rip\b|)"
            R"(DVD-?Rip\b|WEB-?DL\b|WEB-?Rip\b|HDTV\b|[xh]\.?26[45]\b|HEVC\b).*$)"),
        kIgnoreCase);
    title.replace(u'_', u' ');
    if (!title.contains(u' ')) {
        title.replace(u'.', u' ');
    }
    title.remove(details);
    title = title.simplified();
    while (title.endsWith(u'-') || title.endsWith(u'.')) {
        title.chop(1);
    }
    return with_plain_season(title.trimmed());
}

// "[Group] Title [1080p]" is Title, and "[Title]" as well.
QString without_brackets(const QString& name) {
    const QString plain =
        QString::fromStdString(player::mpvacious::remove_text_in_brackets(name.toStdString()));
    static const QRegularExpression word(QStringLiteral(R"(\w)"),
                                         QRegularExpression::UseUnicodePropertiesOption);
    return plain.contains(word)
        ? plain
        : QString::fromStdString(player::mpvacious::title(name.toStdString()));
}

MediaTitle from_name(QString file_name) {
    // "01v2" is the second release of episode 1.
    static const QRegularExpression version(QStringLiteral(R"((?<=\d)v\d\b)"), kIgnoreCase);
    // "Title.S01E02.1080p", "Title Season 2 Episode 3", "Title Episode 3", and
    // the first two without a title.
    static const QRegularExpression scene(
        QStringLiteral(R"(^(?:(.*?)[\s._\-\[(]+)?(?:(S\d+|Season\s*\d+)[\s._-]*E(?:p|pisode)?|)"
                       R"(Ep(?:isode)?)[\s.]*(\d+))"),
        kIgnoreCase);
    static const QRegularExpression japanese(QStringLiteral(R"(^(.*?)[\s_]*第(\d+)[話回])"));
    // "Title 2 - 03", whose first number is not the episode.
    static const QRegularExpression dash(
        QStringLiteral(R"(^(.*[^\s_].*?)[\s_]+-[\s_]+(?!(19|20)\d\d\b)(\d{1,4})(?=[\s_.\[(]|$))"));
    file_name.remove(version);
    if (const auto match = scene.match(file_name); match.hasMatch()) {
        const QString title = without_release_details(without_brackets(match.captured(1)));
        const QString season = match.captured(2);
        return {title.isEmpty() || season.isEmpty() ? title + season
                                                    : with_plain_season(title + u' ' + season),
                match.captured(3).toInt()};
    }
    if (const auto match = japanese.match(file_name); match.hasMatch()) {
        return {without_release_details(without_brackets(match.captured(1))),
                match.captured(2).toInt()};
    }
    if (const auto match = dash.match(file_name); match.hasMatch()) {
        return {without_release_details(without_brackets(match.captured(1))),
                match.captured(3).toInt()};
    }
    const std::string name = file_name.toStdString();
    MediaTitle result;
    result.title = without_release_details(QString::fromStdString(player::mpvacious::title(name)));
    const std::string episode = player::mpvacious::tag_format(name).episode;
    if (!episode.empty()) {
        result.episode = std::stoi(episode);
    }
    return result;
}

bool is_season(const QString& name) {
    static const QRegularExpression season(QStringLiteral(R"(^(S|Season\s*)\d+$)"), kIgnoreCase);
    return season.match(name).hasMatch();
}

// A folder names a work and perhaps its season and the episodes in it, so a
// number is never an episode.
QString folder_title(const QFileInfo& file) {
    static const QRegularExpression episodes(
        QStringLiteral(R"([\s(\[]+(-\s+\d+|\d+\s*[-~]\s*\d+)[)\]]?\s*$)"));
    const QFileInfo folder(file.path());
    QString name = folder.fileName();
    // "Title/Season 2/03.mkv"
    if (is_season(name)) {
        name = QFileInfo(folder.path()).fileName() + u' ' + name;
    }
    return without_release_details(
        without_release_details(without_brackets(name)).remove(episodes));
}

}  // namespace

MediaTitle media_title(const QString& path) {
    const QFileInfo file(path);
    MediaTitle result = from_name(file.fileName());
    bool number = false;
    const int value = result.title.toInt(&number);
    if (number && !result.episode) {
        return {folder_title(file), value};
    }
    if (result.title.isEmpty()) {
        result.title = folder_title(file);
    } else if (is_season(result.title)) {
        // "Title/S02E03.mkv", whose folder may name the season as well.
        const QString folder = folder_title(file);
        const QString seasoned = with_plain_season(folder + u' ' + result.title);
        result.title = folder.endsWith(seasoned.mid(folder.size())) ? folder : seasoned;
    }
    return result;
}

}  // namespace niratan::jiten
