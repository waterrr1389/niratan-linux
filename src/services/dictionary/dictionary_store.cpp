// SPDX-License-Identifier: GPL-3.0-or-later

#include "dictionary_store.h"

#include <hoshidicts/importer.hpp>
#include <zip.h>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <limits>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace niratan::dictionary {

namespace {

// DictionaryManager.dictionaryCatalogGeneration: shared by every window, so a
// publish or remove in the settings window reaches a lookup already running.
std::atomic<std::uint64_t> generation{0};

std::filesystem::path hidden_sibling(const std::filesystem::path& root, const char* prefix) {
    std::random_device device;
    std::mt19937 generator(device());
    std::uniform_int_distribution<unsigned> distribution(0, 0xffffff);
    return root / (prefix + std::to_string(distribution(generator)));
}

}  // namespace

std::uint64_t dictionary_content_generation() {
    return generation.load();
}

namespace {

std::filesystem::path temporary_sibling(const std::filesystem::path& root) {
    return hidden_sibling(root, ".import-");
}

// BookStorage.load(DictionaryIndex.self, from:) requires every field.
std::optional<DictionaryIndex> read_installed_index(const std::filesystem::path& directory) {
    QFile file(QString::fromStdString((directory / "index.json").string()));
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return decode_dictionary_index(file.readAll());
}

bool safe_directory_name(std::string_view title) {
    if (title.empty() || title.contains('\0')) {
        return false;
    }
    const std::filesystem::path name(title);
    return !name.is_absolute() && !name.has_parent_path() && name != "." && name != "..";
}

// hoshidicts constructs and may remove a directory using the archive's
// title. Check it before passing a user-supplied or downloaded file to it.
bool safe_archive_title(const std::filesystem::path& path) {
    const std::unique_ptr<zip_t, decltype(&zip_discard)> zip(
        zip_open(path.c_str(), ZIP_RDONLY, nullptr), zip_discard);
    if (!zip) {
        return false;
    }
    zip_stat_t index{};
    if (zip_stat(zip.get(), "index.json", 0, &index) != 0 || !(index.valid & ZIP_STAT_SIZE) ||
        index.size > 1024 * 1024) {
        return false;
    }
    const std::unique_ptr<zip_file_t, decltype(&zip_fclose)> file(
        zip_fopen_index(zip.get(), index.index, 0), zip_fclose);
    if (!file) {
        return false;
    }
    QByteArray bytes(static_cast<qsizetype>(index.size), Qt::Uninitialized);
    qsizetype offset = 0;
    while (offset < bytes.size()) {
        const auto count = zip_fread(file.get(), bytes.data() + offset, bytes.size() - offset);
        if (count <= 0) {
            return false;
        }
        offset += count;
    }
    const auto object = QJsonDocument::fromJson(bytes).object();
    const auto title = object.value(QStringLiteral("title")).toString().toStdString();
    return safe_directory_name(title);
}

std::string directory_name(const std::filesystem::path& directory) {
    return directory.filename().string();
}

std::size_t meta_count(const ::SummaryMetaCount& counts, const std::string& mode) {
    const auto it = counts.find(mode);
    return it == counts.end() ? 0 : it->second;
}

// The importer counts term meta per mode; Niratan's pitch count covers both
// the pitch and the ipa modes.
struct ImportedCounts {
    std::size_t terms = 0;
    std::size_t frequencies = 0;
    std::size_t pitches = 0;
    std::size_t kanji = 0;
};

ImportedCounts imported_counts(const ::ImportResult& imported) {
    const auto& counts = imported.summary.counts;
    return ImportedCounts{counts.terms.total, meta_count(counts.termMeta, "freq"),
                          meta_count(counts.termMeta, "pitch") + meta_count(counts.termMeta, "ipa"),
                          counts.kanji.total};
}

std::vector<DictionaryType> written_types(const ImportedCounts& counts) {
    std::vector<DictionaryType> types;
    if (counts.terms > 0) {
        types.push_back(DictionaryType::term);
    }
    if (counts.frequencies > 0) {
        types.push_back(DictionaryType::frequency);
    }
    if (counts.pitches > 0) {
        types.push_back(DictionaryType::pitch);
    }
    if (counts.kanji > 0) {
        types.push_back(DictionaryType::kanji);
    }
    return types;
}

int count_as_int(std::size_t count) {
    constexpr std::size_t max = static_cast<std::size_t>(std::numeric_limits<int>::max());
    return static_cast<int>(count > max ? max : count);
}

}  // namespace

DictionaryStore::DictionaryStore(std::filesystem::path root) : root_(std::move(root)) {}

ImportOutcome DictionaryStore::import_zip(const std::filesystem::path& zip) const {
    return import(zip, std::nullopt, {});
}

ImportOutcome DictionaryStore::replace_zip(const std::filesystem::path& zip, DictionaryType type,
                                           std::string_view old_title) const {
    return import(zip, type, old_title);
}

ImportOutcome DictionaryStore::import(const std::filesystem::path& zip,
                                      std::optional<DictionaryType> selected_type,
                                      std::string_view old_title) const {
    ImportOutcome outcome;
    if (root_.empty()) {
        outcome.error = "no data root";
        return outcome;
    }
    if (!safe_archive_title(zip)) {
        outcome.error = "cannot read a valid dictionary title from index.json";
        return outcome;
    }
    std::error_code error;
    std::filesystem::create_directories(root_, error);
    if (error) {
        outcome.error = "cannot create dictionary root: " + error.message();
        return outcome;
    }

    // The importer derives the final directory name from index.title, which
    // is only known after a successful import, so the staging directory
    // cannot be predicted up front.
    const auto staging = temporary_sibling(root_);
    std::filesystem::remove_all(staging, error);

    ::ImportResult imported;
    try {
        imported = dictionary_importer::import(zip.string(), staging.string(), false);
    } catch (const std::exception& exception) {
        std::filesystem::remove_all(staging, error);
        outcome.error = exception.what();
        return outcome;
    }
    if (!imported.success || !safe_directory_name(imported.title)) {
        std::filesystem::remove_all(staging, error);
        outcome.error = imported.error.empty() ? "import failed" : imported.error;
        return outcome;
    }

    const auto produced = staging / imported.title;
    const ImportedCounts counts = imported_counts(imported);
    const auto types = selected_type ? std::vector{*selected_type} : written_types(counts);
    for (const DictionaryType type : types) {
        const auto destination = root_ / std::string(dictionary_type_name(type)) / imported.title;
        std::filesystem::create_directories(destination.parent_path(), error);
        if (error) {
            std::filesystem::remove_all(staging, error);
            outcome.error = "cannot create type directory: " + error.message();
            return outcome;
        }
        if (selected_type && old_title != imported.title &&
            std::filesystem::exists(destination, error)) {
            std::filesystem::remove_all(staging, error);
            outcome.error = "the new dictionary title is already installed";
            return outcome;
        }
        // DictionaryManager.updateDictionaries publishes with moveItem: the
        // copy lands in a hidden sibling and is renamed onto the destination,
        // so a concurrent type scan never sees a half-written dictionary and
        // a failed copy leaves the previous revision installed.
        const auto publish = hidden_sibling(destination.parent_path(), ".publish-");
        std::filesystem::remove_all(publish, error);
        if (!error) {
            std::filesystem::copy(produced, publish, std::filesystem::copy_options::recursive,
                                  error);
        }
        if (!error) {
            std::filesystem::remove_all(destination, error);
        }
        if (!error) {
            std::filesystem::rename(publish, destination, error);
        }
        if (error) {
            std::error_code ignored;
            std::filesystem::remove_all(publish, ignored);
            std::filesystem::remove_all(staging, ignored);
            outcome.error = "cannot publish imported dictionary: " + error.message();
            return outcome;
        }
        outcome.directories.push_back(destination);
    }
    std::filesystem::remove_all(staging, error);

    if (std::ranges::find(types, DictionaryType::term) != types.end()) {
        outcome.directory =
            root_ / std::string(dictionary_type_name(DictionaryType::term)) / imported.title;
    } else if (!outcome.directories.empty()) {
        outcome.directory = outcome.directories.front();
    }
    outcome.term_count = count_as_int(counts.terms);
    outcome.freq_count = count_as_int(counts.frequencies);
    outcome.pitch_count = count_as_int(counts.pitches);
    outcome.kanji_count = count_as_int(counts.kanji);
    outcome.ok = true;
    generation.fetch_add(1);
    return outcome;
}

std::vector<DictionaryInfo>
DictionaryStore::installed(DictionaryType type, std::vector<DictionaryIndex>* indexes) const {
    if (root_.empty()) {
        return {};
    }
    const std::filesystem::path directory = root_ / std::string(dictionary_type_name(type));
    std::error_code error;
    std::filesystem::create_directories(directory, error);
    if (error || !std::filesystem::is_directory(directory, error)) {
        return {};
    }

    std::vector<DictionaryInfo> dictionaries;
    for (const auto& entry : std::filesystem::directory_iterator(directory, error)) {
        if (error) {
            break;
        }
        const std::string name = directory_name(entry.path());
        if (!name.empty() && name.front() == '.') {
            continue;
        }
        if (!entry.is_directory()) {
            std::error_code remove_error;
            std::filesystem::remove_all(entry.path(), remove_error);
            continue;
        }
        auto index = read_installed_index(entry.path());
        if (!index) {
            std::error_code remove_error;
            std::filesystem::remove_all(entry.path(), remove_error);
            continue;
        }
        if (indexes) {
            indexes->push_back(std::move(*index));
        }
        dictionaries.push_back(DictionaryInfo{entry.path(), name});
    }
    return dictionaries;
}

std::vector<std::filesystem::path> DictionaryStore::installed() const {
    std::vector<std::filesystem::path> directories;
    for (const DictionaryType type : {DictionaryType::term, DictionaryType::frequency,
                                      DictionaryType::pitch, DictionaryType::kanji}) {
        for (const DictionaryInfo& dictionary : installed(type)) {
            directories.push_back(dictionary.path);
        }
    }
    return directories;
}

bool DictionaryStore::remove(DictionaryType type, std::string_view title) const {
    if (root_.empty() || !safe_directory_name(title)) {
        return false;
    }
    std::error_code error;
    std::filesystem::remove_all(root_ / std::string(dictionary_type_name(type)) / title, error);
    if (error) {
        return false;
    }
    generation.fetch_add(1);
    return true;
}

}  // namespace niratan::dictionary
