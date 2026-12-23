// SPDX-License-Identifier: GPL-3.0-or-later

#include "subdl_models.h"

#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QUrl>

#include <algorithm>

#include "services/subtitles/english_names.h"

namespace niratan::subdl {
namespace {

using Kind = subtitles::Entry::Kind;
using subtitles::FileKind;

QString text_of(const QJsonValue& value) {
    return value.isDouble() ? QString::number(value.toInteger()) : value.toString().trimmed();
}

// SubDL writes 0 for a number it does not know.
std::optional<int> number_of(const QJsonValue& value) {
    const int number = text_of(value).toInt();
    return number > 0 ? std::optional(number) : std::nullopt;
}

bool flag_of(const QJsonValue& value) {
    const QString text = text_of(value).toLower();
    return value.toBool() || text == u"1" || text == u"true";
}

// "EN" and "english" become "en"; a language without a code stays as written.
QString language_of(const QJsonObject& object) {
    QString language = text_of(object.value("language"));
    if (language.isEmpty()) {
        language = text_of(object.value("lang"));
    }
    language = language.toLower();
    const auto known = subtitles::facts_of(QStringLiteral("x.%1.srt").arg(language)).languages;
    return known.size() == 1 ? known.first() : language;
}

QStringList release_names(const QJsonObject& object) {
    QStringList names;
    for (const auto& name : object.value("releases").toArray()) {
        names.append(text_of(name));
    }
    return names;
}

bool machine_translated(const QJsonObject& object) {
    for (const char* flag : {"ai_translated", "machine_translated", "is_ai", "ai"}) {
        if (flag_of(object.value(QLatin1StringView(flag)))) {
            return true;
        }
    }
    QStringList texts = release_names(object);
    for (const char* text : {"release_name", "name", "comment", "author"}) {
        texts.append(text_of(object.value(QLatin1StringView(text))));
    }
    return std::ranges::any_of(texts, subtitles::says_machine_translated);
}

// Only the page's path is taken from the reply.
QString page_of(const QJsonObject& object, const QString& id) {
    QString path = QUrl(text_of(object.value("url"))).path();
    if (!path.startsWith(u"/subtitle/")) {
        path = QUrl(text_of(object.value("link"))).path();
    }
    if (!path.startsWith(u"/subtitle/")) {
        path = QStringLiteral("/subtitle/sd") + entry_number(id);
    }
    return QStringLiteral("https://subdl.com") +
        QString::fromLatin1(QUrl::toPercentEncoding(path, "/"));
}

std::optional<subtitles::Entry> entry_of(const QJsonObject& object) {
    subtitles::Entry entry;
    entry.id = text_of(object.value("sd_id"));
    entry.name = text_of(object.value("name"));
    if (entry.name.isEmpty()) {
        entry.name = text_of(object.value("title"));
    }
    const QString original = text_of(object.value("original_name"));
    if (!original.isEmpty() && original != entry.name) {
        entry.other_names.append(original);
    }
    if (const auto year = number_of(object.value("year"))) {
        entry.year = QString::number(*year);
    }
    const QString type = text_of(object.value("type")).toLower();
    entry.kind = type == u"movie" ? Kind::film : type == u"tv" ? Kind::series : Kind::unknown;
    entry.season = number_of(object.value("season"));
    entry.episode = number_of(object.value("episode"));
    entry.page_url = page_of(object, entry.id);
    return entry_number(entry.id).isEmpty() || entry.name.isEmpty() ? std::nullopt
                                                                    : std::optional(entry);
}

// What the download address of a subtitle is made of.
QString address_of(const QJsonObject& object) {
    static const QRegularExpression in_page(QStringLiteral(R"(^/s/info/([^/]+))"));
    static const QRegularExpression in_file(QStringLiteral(R"(^/subtitle/([^/]+)/[^/]+$)"));
    static const QRegularExpression plain(QStringLiteral(R"(^[A-Za-z0-9_-]+$)"));
    QString address = text_of(object.value("n_id"));
    if (address.isEmpty()) {
        address = in_page.match(QUrl(text_of(object.value("subtitlePage"))).path()).captured(1);
    }
    if (address.isEmpty()) {
        const auto first = object.value("unpack_files").toArray().first().toObject();
        address = in_file.match(QUrl(text_of(first.value("url"))).path()).captured(1);
    }
    return plain.match(address).hasMatch() ? address : QString();
}

QString extension_of(const QString& name) {
    return name.mid(name.lastIndexOf(u'.')).toLower();
}

// A release's name may end in ".x264-GROUP", which is no extension.
QString without_extension(const QString& name) {
    return subtitles::kind_of(name) == FileKind::other ? name : name.left(name.lastIndexOf(u'.'));
}

subtitles::SeasonFile pack_member(const QJsonObject& object, const QString& release,
                                  const subtitles::SiteClaims& pack) {
    const auto season = number_of(object.value("season"));
    const QString language = language_of(object);
    const subtitles::SiteClaims claims{
        .language = language.isEmpty() ? pack.language : language,
        .season = season ? season : pack.season,
        .episode = number_of(object.value("episode")),
        .hearing_impaired = pack.hearing_impaired || flag_of(object.value("hi")),
    };
    const QString name = text_of(object.value("name")).replace(u'\\', u'/');
    return {.name = name,
            .pack = release,
            .facts = subtitles::english_pack_facts(release, name, claims),
            .release = release};
}

std::optional<subtitles::SiteFile> file_of(const QJsonObject& object) {
    subtitles::SiteFile file;
    file.address = address_of(object);
    QString release = text_of(object.value("release_name"));
    if (release.isEmpty()) {
        release = text_of(object.value("name"));
    }
    release = without_extension(release);
    if (file.address.isEmpty() || release.isEmpty()) {
        return std::nullopt;
    }
    const auto season = number_of(object.value("season"));
    const auto from = number_of(object.value("episode_from"));
    const auto to = number_of(object.value("episode_end"));
    const bool ranged = from && to && from != to;
    const bool whole_season = flag_of(object.value("full_season")) || ranged;
    const subtitles::SiteClaims claims{
        .language = language_of(object),
        .season = season,
        .episode = whole_season ? std::nullopt : number_of(object.value("episode")),
        .hearing_impaired = flag_of(object.value("hi")),
    };

    const auto listed = object.value("unpack_files").toArray();
    QList<QJsonObject> texts;
    for (const auto& value : listed) {
        const auto inside = value.toObject();
        if (subtitles::kind_of(text_of(inside.value("name"))) == FileKind::text &&
            !machine_translated(inside)) {
            texts.append(inside);
        }
    }
    const auto alone = subtitles::english_file_facts(release, {}, claims);
    if (!listed.isEmpty() && texts.isEmpty()) {
        // Pictures or another format.
        file.kind = FileKind::closed_pack;
    } else if (texts.size() == 1) {
        const auto& inside = texts.first();
        const QString name = text_of(inside.value("name"));
        file.kind = FileKind::text;
        file.name = release + extension_of(name);
        file.size = inside.value("size").toInteger();
        const auto facts = subtitles::english_file_facts(
            release, name,
            {.language = claims.language,
             .season = claims.season,
             .episode = claims.episode ? claims.episode : number_of(inside.value("episode")),
             .hearing_impaired = claims.hearing_impaired || flag_of(inside.value("hi"))});
        file.contents.append(
            {.name = file.name, .pack = {}, .facts = facts, .release = facts.release});
    } else if (!texts.isEmpty()) {
        file.kind = FileKind::pack;
        for (const auto& inside : texts) {
            file.contents.append(pack_member(inside, release, claims));
        }
    } else if (whole_season || !alone.episodes == bool(alone.season)) {
        // A pack that does not say what it holds.
        file.kind = FileKind::pack;
    } else {
        file.kind = FileKind::text;
        file.name = release + QStringLiteral(".srt");
        auto facts = alone;
        facts.unclear = true;
        file.contents.append(
            {.name = file.name, .pack = {}, .facts = facts, .release = facts.release});
    }
    if (file.name.isEmpty()) {
        file.name = release + QStringLiteral(".zip");
    }
    file.facts = alone;
    if (ranged) {
        file.facts.episodes = subtitles::EpisodeRange{*from, *to};
    }
    return file;
}

}  // namespace

QString entry_number(const QString& id) {
    static const QRegularExpression number(QStringLiteral(R"(^(?:sd)?(\d+)$)"));
    return number.match(id).captured(1);
}

std::optional<QList<subtitles::Entry>> parse_entries(const QByteArray& reply) {
    const auto object = QJsonDocument::fromJson(reply).object();
    if (!object.value("results").isArray() && !object.value("match").isObject()) {
        return std::nullopt;
    }
    QList<QJsonObject> listed{object.value("match").toObject()};
    for (const char* list : {"results", "alternates"}) {
        for (const auto& value : object.value(QLatin1StringView(list)).toArray()) {
            listed.append(value.toObject());
        }
    }
    QList<subtitles::Entry> entries;
    for (const auto& item : listed) {
        const auto entry = entry_of(item);
        if (!entry) {
            continue;
        }
        const auto known =
            std::ranges::find(entries, entry_number(entry->id),
                              [](const auto& other) { return entry_number(other.id); });
        if (known == entries.end()) {
            entries.append(*entry);
        } else {
            // The list knows more of the work than the match does.
            known->other_names += entry->other_names;
            known->year = known->year.isEmpty() ? entry->year : known->year;
            known->kind = known->kind == Kind::unknown ? entry->kind : known->kind;
        }
    }
    return entries;
}

std::optional<Page> parse_files(const QByteArray& reply) {
    const auto object = QJsonDocument::fromJson(reply).object();
    if (!object.value("subtitles").isArray()) {
        return std::nullopt;
    }
    Page page;
    page.pages = number_of(object.value("totalPages"));
    bool understood = false;
    for (const auto& value : object.value("subtitles").toArray()) {
        ++page.listed;
        const auto item = value.toObject();
        const QString language = language_of(item);
        const bool foreign = !language.isEmpty() && language != u"en";
        if (foreign || machine_translated(item)) {
            understood = true;
        } else if (const auto file = file_of(item)) {
            understood = true;
            page.files.append(*file);
        }
    }
    return understood || page.listed == 0 ? std::optional(page) : std::nullopt;
}

std::optional<int> parse_account(const QByteArray& reply) {
    const auto object = QJsonDocument::fromJson(reply).object();
    const auto usage = object.value("usage").toObject();
    if (usage.isEmpty() && object.value("plan").toObject().isEmpty()) {
        return std::nullopt;
    }
    return usage.value("downloads").toObject().value("remaining").toInt(-1);
}

QString error_code(const QByteArray& reply) {
    const auto error = QJsonDocument::fromJson(reply).object().value("error");
    return (error.isObject() ? error.toObject().value("code") : error).toString().toLower();
}

std::optional<qsizetype> entry_named(const QList<subtitles::Entry>& entries, const QString& title,
                                     const QString& year) {
    const QString wanted = subtitles::english_title_key(title);
    QList<qsizetype> named;
    for (qsizetype index = 0; index < entries.size() && !wanted.isEmpty(); ++index) {
        const auto& entry = entries.at(index);
        const bool same = std::ranges::any_of(
            QStringList{entry.name} + entry.other_names, [&wanted](const QString& name) {
                return subtitles::english_title_key(subtitles::without_year(name)) == wanted;
            });
        if (same && (year.isEmpty() || entry.year == year)) {
            named.append(index);
        }
    }
    return named.size() == 1 ? std::optional(named.first()) : std::nullopt;
}

void mark_shared_titles(QList<subtitles::Entry>& entries) {
    QHash<QString, int> works;
    const auto keys = [](const subtitles::Entry& entry) {
        QStringList result;
        for (const auto& name : QStringList{entry.name} + entry.other_names) {
            result.append(subtitles::english_title_key(subtitles::without_year(name)));
        }
        result.removeDuplicates();
        return result;
    };
    for (const auto& entry : std::as_const(entries)) {
        for (const auto& key : keys(entry)) {
            ++works[key];
        }
    }
    for (auto& entry : entries) {
        entry.shared_title = entry.shared_title ||
            std::ranges::any_of(keys(entry), [&works](const auto& key) { return works[key] > 1; });
    }
}

}  // namespace niratan::subdl
