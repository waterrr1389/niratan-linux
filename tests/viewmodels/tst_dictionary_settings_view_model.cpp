// SPDX-License-Identifier: GPL-3.0-or-later

#include "viewmodels/dictionary/dictionary_settings_view_model.h"

#include "data_root.h"
#include "setup_step.h"
#include "yomitan_fixture.h"

#include <QFile>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QHash>
#include <QScopeGuard>
#include <QTcpServer>
#include <QTcpSocket>
#include <QStringList>
#include <QUrl>
#include <QSignalSpy>
#include <QTest>

#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "models/dictionary/dictionary_config.h"
#include "models/dictionary/dictionary_index.h"
#include "services/anki/anki_config.h"
#include "services/dictionary/dictionary_config_store.h"
#include "services/dictionary/dictionary_store.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/global_settings.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "viewmodels/settings/settings_view_model.h"

using niratan::dictionary::DictionaryConfig;
using niratan::dictionary::DictionaryEntry;
using niratan::dictionary::DictionaryStore;
using niratan::dictionary::load_collapsed_dictionaries;
using niratan::dictionary::load_dictionary_config;
using niratan::dictionary::save_collapsed_dictionaries;
using niratan::dictionary::save_dictionary_config;
using niratan::profiles::ContentLanguage;
using niratan::profiles::ProfileRepository;
using niratan::test::minimal_index;
using niratan::test::minimal_term_bank;
using niratan::test::TempDataRoot;
using niratan::test::write_bytes;
using niratan::test::write_stored_zip;
using niratan::viewmodels::DictionarySettingsViewModel;

namespace {

// The fixture only answers localhost requests on an OS-assigned port.
class DictionaryHttpFixture : public QTcpServer {
   public:
    DictionaryHttpFixture() {
        connect(this, &QTcpServer::newConnection, this, [this] {
            while (auto* socket = nextPendingConnection()) {
                connect(socket, &QTcpSocket::readyRead, socket, [this, socket] {
                    auto request = socket->property("request").toByteArray() + socket->readAll();
                    if (!request.contains("\r\n\r\n")) {
                        socket->setProperty("request", request);
                        return;
                    }
                    const auto path = request.split(' ').value(1);
                    requests.append(path);
                    const bool found = responses.contains(path);
                    const auto body = responses.value(path);
                    socket->write(QByteArray(found ? "HTTP/1.1 200 OK" : "HTTP/1.1 404 Not Found") +
                                  "\r\nConnection: close\r\nContent-Length: " +
                                  QByteArray::number(body.size()) + "\r\n\r\n" + body);
                    socket->disconnectFromHost();
                });
                connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
            }
        });
    }

    std::string url(const QByteArray& path) const {
        return ("http://127.0.0.1:" + QByteArray::number(serverPort()) + path).toStdString();
    }

    QHash<QByteArray, QByteArray> responses;
    QList<QByteArray> requests;
};

QByteArray index_json(const QString& title, const QString& revision, const std::string& index,
                      const std::string& archive) {
    return QJsonDocument(QJsonObject{{"title", title},
                                     {"revision", revision},
                                     {"format", 3},
                                     {"isUpdatable", false},
                                     {"indexUrl", QString::fromStdString(index)},
                                     {"downloadUrl", QString::fromStdString(archive)}})
        .toJson(QJsonDocument::Compact);
}

const QByteArray kProbeTermBank =
    QByteArrayLiteral("[[\"decide\",\"\",\"\",\"v\",0,[\"to make up one's mind\"],1,\"\"]]");
const QByteArray kSecondTermBank =
    QByteArrayLiteral("[[\"second\",\"\",\"\",\"\",0,[\"second\"],2,\"\"]]");

std::filesystem::path path_in(const TempDataRoot& root, const char* name) {
    return std::filesystem::path(root.path().toStdString()) / name;
}

bool install_zip(const std::filesystem::path& zip) {
    return DictionaryStore(niratan::storage::dictionaries_root()).import_zip(zip).ok;
}

// Probe is a term dictionary with a frequency bank, so the typed store has a
// Term and a Frequency directory named Probe.
struct Fixture {
    TempDataRoot data;
    bool imported = false;

    Fixture() {
        const auto zip = path_in(data, "probe.zip");
        write_stored_zip(
            zip,
            {{"index.json", minimal_index(QStringLiteral("Probe"))},
             {"term_bank_1.json", kProbeTermBank},
             {"term_meta_bank_1.json", QByteArrayLiteral(R"([["decide","freq",100]])")}});
        imported = install_zip(zip);
    }
};

std::filesystem::path profile_directory(const std::string& profile_id) {
    ProfileRepository repository{niratan::storage::data_root()};
    const auto directory = repository.profile_directory(profile_id);
    return directory.value_or(std::filesystem::path{});
}

std::optional<DictionaryConfig> saved_config(const std::string& profile_id) {
    const auto directory = profile_directory(profile_id);
    if (directory.empty()) {
        return std::nullopt;
    }
    return load_dictionary_config(directory / "dictionary_config.json");
}

std::optional<QJsonObject> saved_config_object(const std::string& profile_id) {
    const auto directory = profile_directory(profile_id);
    if (directory.empty()) {
        return std::nullopt;
    }
    QFile file(QString::fromStdString((directory / "dictionary_config.json").string()));
    if (!file.open(QIODevice::ReadOnly)) {
        return std::nullopt;
    }
    return QJsonDocument::fromJson(file.readAll()).object();
}

QString row_text(const QVariantList& rows, qsizetype index) {
    return rows.at(index).toMap().value(QStringLiteral("title")).toString();
}

bool row_enabled(const QVariantList& rows, qsizetype index) {
    return rows.at(index).toMap().value(QStringLiteral("enabled")).toBool();
}

// Creates the English profile and makes it active; hands back its id.
void activate_english_profile(std::string& id) {
    ProfileRepository repository{niratan::storage::data_root()};
    const auto english =
        repository.create_profile("English", ContentLanguage::english, std::nullopt);
    QVERIFY(english.profile.has_value());
    QVERIFY(!repository.set_active_profile(english.profile->id).has_value());
    id = english.profile->id;
}

// The bytes of fixture.zip written into root with entries, as a server sends them.
void archive_bytes(const TempDataRoot& root,
                   const std::vector<std::pair<QString, QByteArray>>& entries, QByteArray& bytes) {
    const auto zip = std::filesystem::path(root.path().toStdString()) / "fixture.zip";
    write_stored_zip(zip, entries);
    QFile archive(QString::fromStdString(zip.string()));
    QVERIFY(archive.open(QIODevice::ReadOnly));
    bytes = archive.readAll();
}

// Makes both copies of Probe updatable to the title New.
void serve_renamed_update(const Fixture& fixture, DictionaryHttpFixture& http) {
    const auto root = niratan::storage::dictionaries_root();
    const std::vector<std::pair<QString, QByteArray>> banks[] = {
        {{"term_bank_1.json", minimal_term_bank()}},
        {{"term_meta_bank_1.json", QByteArrayLiteral(R"([["decide","freq",100]])")}}};
    const char* const types[] = {"Term", "Frequency"};
    for (int i = 0; i < 2; ++i) {
        const QByteArray index = QByteArray("/index-") + types[i];
        const QByteArray archive = QByteArray("/archive-") + types[i];
        QVERIFY(write_bytes(root / types[i] / "Probe/index.json",
                            index_json("Probe", "1", http.url(index), "")));
        const auto revised = index_json("New", "2", http.url(index), http.url(archive));
        auto entries = banks[i];
        entries.emplace_back("index.json", revised);
        http.responses.insert(index, revised);
        archive_bytes(fixture.data, entries, http.responses[archive]);
    }
}

// Updates the copy of Probe installed under `type`.
void update_one(DictionarySettingsViewModel& model, const QString& type) {
    QVariantList selected = model.updateCandidates();
    selected.removeIf([&type](const QVariant& candidate) {
        return candidate.toMap().value("type").toString() != type;
    });
    QCOMPARE(selected.size(), 1);
    QSignalSpy finished(&model, &DictionarySettingsViewModel::dictionaryUpdateFinished);
    model.updateDictionaries(selected);
    QTRY_COMPARE(finished.count(), 1);
}

// Every file of a profile by name.
std::map<std::string, QByteArray> profile_files(const std::string& profile_id) {
    std::map<std::string, QByteArray> files;
    for (const auto& entry : std::filesystem::directory_iterator(profile_directory(profile_id))) {
        QFile file(QString::fromStdString(entry.path().string()));
        if (file.open(QIODevice::ReadOnly)) {
            files[entry.path().filename().string()] = file.readAll();
        }
    }
    return files;
}

}  // namespace

class DictionarySettingsViewModelTest : public QObject {
    Q_OBJECT

   private slots:
    void recommendation_download_checks_index_and_enables_archive_title();
    void failed_recommendation_run_keeps_prior_import_without_saving_config();
    void checks_and_updates_a_disabled_dictionary();
    void renamed_update_keeps_every_reference();
    void renamed_update_reaches_the_profiles_that_are_not_active();
    void renamed_update_leaves_a_damaged_active_config();
    void renamed_update_finishes_after_its_page_is_left();
    void references_follow_the_new_title_before_the_old_copy_goes();
    void collapsed_titles_are_saved_for_the_active_profile();
    void a_late_open_result_cannot_override_a_mutation();
    void enabling_a_title_writes_the_config();
    void a_category_change_is_term_only();
    void moving_reorders_and_renumbers_the_selected_list();
    void removing_deletes_only_the_selected_type();
    void importing_into_a_non_default_profile_enables_and_saves();
    void import_failures_are_reported();
};

void DictionarySettingsViewModelTest::
    recommendation_download_checks_index_and_enables_archive_title() {
    using namespace niratan::dictionary;
    TempDataRoot root;
    QVERIFY(root.isValid());
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    QByteArray archive;
    NIRATAN_SETUP(
        archive_bytes(root,
                      {{"index.json", minimal_index(QStringLiteral("Archive Title"))},
                       {"term_bank_1.json", minimal_term_bank()},
                       {"term_meta_bank_1.json", QByteArrayLiteral(R"([["decide","freq",100]])")}},
                      archive));
    http.responses.insert("/index", index_json("Remote Title", "2", "", http.url("/archive")));
    http.responses.insert("/archive", archive);
    DictionarySettingsViewModel model(
        {{"probe", "Recommended", DictionaryType::term, http.url("/index"), http.url("/unused")}});
    model.refresh();
    QSignalSpy finished(&model, &DictionarySettingsViewModel::recommendationDownloadFinished);
    model.downloadRecommendations({QStringLiteral("probe")});
    QVERIFY(model.isImporting());
    QCOMPARE(model.currentImport(), QStringLiteral("Fetching Recommended"));
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(!model.isImporting());
    QCOMPARE(http.requests, (QList<QByteArray>{"/index", "/archive"}));
    QCOMPARE(row_text(model.rows(), 0), QStringLiteral("Archive Title"));
    QVERIFY(model.rows().front().toMap().value("enabled").toBool());
    QVERIFY(!niratan::settings::GlobalSettings::at_data_root().last_dictionary_update());
    model.selectType(QStringLiteral("Frequency"));
    bool frequency_found = false;
    for (const QVariant& value : model.rows()) {
        const QVariantMap row = value.toMap();
        if (row.value(QStringLiteral("title")).toString() == QStringLiteral("Archive Title")) {
            frequency_found = true;
            QVERIFY(row.value(QStringLiteral("enabled")).toBool());
        }
    }
    QVERIFY(frequency_found);
}

void DictionarySettingsViewModelTest::
    failed_recommendation_run_keeps_prior_import_without_saving_config() {
    using namespace niratan::dictionary;
    TempDataRoot root;
    QVERIFY(root.isValid());
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    QByteArray archive;
    NIRATAN_SETUP(archive_bytes(root,
                                {{"index.json", minimal_index(QStringLiteral("First"))},
                                 {"term_bank_1.json", minimal_term_bank()}},
                                archive));
    http.responses.insert("/first", archive);
    DictionarySettingsViewModel model({
        {"first", "First", DictionaryType::term, {}, http.url("/first")},
        {"second", "Second", DictionaryType::term, {}, http.url("/missing")},
    });
    model.refresh();
    QSignalSpy finished(&model, &DictionarySettingsViewModel::recommendationDownloadFinished);
    model.downloadRecommendations({QStringLiteral("second"), QStringLiteral("first")});
    QVERIFY(model.isImporting());
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(!model.isImporting());
    QCOMPARE(http.requests, (QList<QByteArray>{"/first", "/missing"}));
    QVERIFY(
        std::filesystem::exists(niratan::storage::dictionaries_root() / "Term/First/index.json"));
    QVERIFY(model.error().startsWith(QStringLiteral("Failed to download dictionaries:")));
    ProfileRepository repository(niratan::storage::data_root());
    const auto directory = repository.profile_directory(repository.active_profile().id);
    QVERIFY(directory);
    QVERIFY(!std::filesystem::exists(*directory / "dictionary_config.json"));
}

void DictionarySettingsViewModelTest::checks_and_updates_a_disabled_dictionary() {
    using namespace niratan::dictionary;
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    const auto installed = niratan::storage::dictionaries_root() / "Term/Probe/index.json";
    QFile local(QString::fromStdString(installed.string()));
    QVERIFY(local.open(QIODevice::WriteOnly | QIODevice::Truncate));
    const auto old = index_json("Probe", "10", http.url("/index"), "");
    QCOMPARE(local.write(old), old.size());
    local.close();
    const auto updated = index_json("Probe", "9", http.url("/index"), http.url("/archive"));
    const auto zip = installed.parent_path().parent_path().parent_path() / "updated.zip";
    write_stored_zip(zip, {{"index.json", updated}, {"term_bank_1.json", minimal_term_bank()}});
    QFile archive(QString::fromStdString(zip.string()));
    QVERIFY(archive.open(QIODevice::ReadOnly));
    http.responses.insert("/index", updated);
    http.responses.insert("/archive", archive.readAll());
    DictionarySettingsViewModel model;
    model.refresh();
    model.setEnabled(QStringLiteral("Probe"), false);
    QVERIFY(model.hasUpdatableDictionaries());
    QCOMPARE(model.lastUpdate(), QStringLiteral("Never"));
    QSignalSpy checked(&model, &DictionarySettingsViewModel::updateCheckFinished);
    model.checkForUpdates();
    QVERIFY(model.isCheckingUpdates());
    QTRY_COMPARE(checked.count(), 1);
    QVERIFY(!model.isCheckingUpdates());
    QVERIFY(!niratan::settings::GlobalSettings::at_data_root().last_dictionary_update());
    const auto candidates = model.updateCandidates();
    QCOMPARE(candidates.size(), 1);
    QCOMPARE(candidates.front().toMap().value("title").toString(), QStringLiteral("Probe"));
    QCOMPARE(candidates.front().toMap().value("revision").toString(), QStringLiteral("10"));
    QSignalSpy finished(&model, &DictionarySettingsViewModel::dictionaryUpdateFinished);
    model.updateDictionaries(candidates);
    QVERIFY(model.isUpdating());
    QTRY_COMPARE(finished.count(), 1);
    QVERIFY(!model.isUpdating());
    QCOMPARE(http.requests, (QList<QByteArray>{"/index", "/index", "/archive"}));
    QVERIFY(model.updateCandidates().isEmpty());
    QVERIFY(niratan::settings::GlobalSettings::at_data_root().last_dictionary_update());
    QVERIFY(model.lastUpdate() != QStringLiteral("Never"));
    QVERIFY(local.open(QIODevice::ReadOnly));
    // The library's index.json is the import summary: it carries the six
    // keys Niratan reads, with the archive's values, plus its own counts.
    const QJsonObject written = QJsonDocument::fromJson(local.readAll()).object();
    const QJsonObject expected = QJsonDocument::fromJson(updated).object();
    QCOMPARE(expected.size(), 6);
    for (auto it = expected.begin(); it != expected.end(); ++it) {
        QVERIFY2(written.contains(it.key()), qPrintable(it.key()));
        QCOMPARE(written.value(it.key()), it.value());
    }
    QVERIFY(!model.rows().empty());
    QVERIFY(!model.rows().front().toMap().value("enabled").toBool());
}

void DictionarySettingsViewModelTest::collapsed_titles_are_saved_for_the_active_profile() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionarySettingsViewModel model;
    model.refresh();
    model.setEnabled(QStringLiteral("Probe"), false);
    QCOMPARE(model.termDictionaryTitles(), QStringList{QStringLiteral("Probe")});
    model.toggleCollapsed(QStringLiteral("Probe"));
    QCOMPARE(model.collapsedTitles(), QStringList{QStringLiteral("Probe")});
    DictionarySettingsViewModel reopened;
    reopened.refresh();
    QCOMPARE(reopened.collapsedTitles(), QStringList{QStringLiteral("Probe")});
    reopened.toggleCollapsed(QStringLiteral("Probe"));
    model.refresh();
    QVERIFY(model.collapsedTitles().isEmpty());
}

void DictionarySettingsViewModelTest::renamed_update_keeps_every_reference() {
    using namespace niratan::dictionary;
    using niratan::anki::DictionaryCategory;
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    const auto root = niratan::storage::dictionaries_root();
    NIRATAN_SETUP(serve_renamed_update(fixture, http));

    ProfileRepository profiles(niratan::storage::data_root());
    const auto active = profiles.active_profile();
    const auto other = profiles.create_profile("Other", ContentLanguage::english, std::nullopt);
    QVERIFY(other.profile);
    DictionaryConfig config;
    config.term_dictionaries = {DictionaryEntry{"Probe", false, 0, DictionaryCategory::exclude}};
    for (const auto& id : {active.id, other.profile->id}) {
        const auto directory = profiles.profile_directory(id);
        QVERIFY(directory);
        QVERIFY(save_dictionary_config(*directory / "dictionary_config.json", config));
        QVERIFY(save_collapsed_dictionaries(*directory / "collapsed.json", {"Probe"}));
    }
    niratan::anki::AnkiConfigStore anki(niratan::storage::data_root(), profiles);
    anki.settings().field_mappings = {
        {"Back", "{single-glossary-Probe} {single-glossary-Other}"},
        {"Brief", "{single-glossary-Probe-brief}{single-glossary-probe-no-dictionary}"},
        {"Marker", "{single-glossary-probe}"}};
    QVERIFY(anki.save().ok);
    niratan::viewmodels::SettingsViewModel preferences;
    preferences.setFrequencySortDictionary(QStringLiteral("Probe"));

    DictionarySettingsViewModel model;
    model.refresh();
    QSignalSpy checked(&model, &DictionarySettingsViewModel::updateCheckFinished);
    model.checkForUpdates();
    QVERIFY(model.isCheckingUpdates());
    QTRY_COMPARE(checked.count(), 1);
    QCOMPARE(model.updateCandidates().size(), 2);
    QSignalSpy finished(&model, &DictionarySettingsViewModel::dictionaryUpdateFinished);

    // Glossaries and the collapsed state belong to the term dictionary, which
    // keeps its title when only the frequency dictionary is updated.
    NIRATAN_SETUP(update_one(model, QStringLiteral("Frequency")));
    QVERIFY(model.error().isEmpty());
    QVERIFY(std::filesystem::exists(root / "Frequency/New/index.json"));
    const auto mappings = anki.settings().field_mappings;
    anki.load();
    QCOMPARE(anki.settings().field_mappings, mappings);
    QCOMPARE(load_collapsed_dictionaries(profile_directory(active.id) / "collapsed.json"),
             (std::set<std::string>{"Probe"}));

    model.updateDictionaries(model.updateCandidates());
    QTRY_COMPARE(finished.count(), 2);
    QVERIFY(model.error().isEmpty());
    QVERIFY(!std::filesystem::exists(root / "Term/Probe"));
    QVERIFY(std::filesystem::exists(root / "Term/New/index.json"));
    const auto active_config = saved_config(active.id);
    QVERIFY(active_config);
    QCOMPARE(active_config->term_dictionaries,
             (std::vector<DictionaryEntry>{{"New", false, 0, DictionaryCategory::exclude}}));
    const auto other_config = saved_config(other.profile->id);
    QVERIFY(other_config);
    QCOMPARE(other_config->term_dictionaries, active_config->term_dictionaries);
    QCOMPARE(load_collapsed_dictionaries(profile_directory(active.id) / "collapsed.json"),
             (std::set<std::string>{"New"}));
    QCOMPARE(load_collapsed_dictionaries(profile_directory(other.profile->id) / "collapsed.json"),
             (std::set<std::string>{"New"}));
    anki.load();
    QCOMPARE(anki.settings().field_mappings.at("Back"),
             std::string("{single-glossary-New} {single-glossary-Other}"));
    QCOMPARE(anki.settings().field_mappings.at("Brief"),
             std::string("{single-glossary-New-brief}{single-glossary-new-no-dictionary}"));
    QCOMPARE(anki.settings().field_mappings.at("Marker"), std::string("{single-glossary-new}"));
    niratan::viewmodels::SettingsViewModel renamed_preferences;
    QCOMPARE(renamed_preferences.frequencySortDictionary(), QStringLiteral("New"));
}

// The dictionary files are shared, so a new title is carried into every profile
// that names the old one, by the rules of the updated type.
void DictionarySettingsViewModelTest::renamed_update_reaches_the_profiles_that_are_not_active() {
    using namespace niratan::dictionary;
    using niratan::anki::DictionaryCategory;
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    NIRATAN_SETUP(serve_renamed_update(fixture, http));

    ProfileRepository profiles(niratan::storage::data_root());
    const auto first = profiles.active_profile();
    DictionaryConfig config;
    config.term_dictionaries = {{"Other", true, 0},
                                {"Probe", false, 4, DictionaryCategory::monolingual},
                                {"Last", true, 7}};
    config.frequency_dictionaries = {{"Probe", true, 3}, {"Rank", false, 5}};
    QVERIFY(save_dictionary_config(profile_directory(first.id) / "dictionary_config.json", config));
    QVERIFY(save_collapsed_dictionaries(profile_directory(first.id) / "collapsed.json",
                                        {"Other", "Probe"}));
    const std::string mapping = "{single-glossary-Probe-brief}{single-glossary-probe}";
    niratan::anki::AnkiConfigStore anki(niratan::storage::data_root(), profiles);
    anki.settings().field_mappings = {{"Back", mapping}};
    anki.settings().tags = "kept";
    QVERIFY(anki.save().ok);
    niratan::viewmodels::SettingsViewModel preferences;
    preferences.setFrequencySortDictionary(QStringLiteral("Probe"));

    const auto copy = profiles.create_profile("Copy", ContentLanguage::japanese, first.id).profile;
    QVERIFY(copy);
    const auto damaged =
        profiles.create_profile("Damaged", ContentLanguage::japanese, first.id).profile;
    QVERIFY(damaged);
    for (const char* name : {"dictionary_config.json", "collapsed.json"}) {
        QVERIFY(write_bytes(profile_directory(damaged->id) / name, "[\"Probe\", 1"));
    }
    QVERIFY(write_bytes(profile_directory(damaged->id) / "anki_config.json",
                        R"({"fieldMappings":{"Back":"{single-glossary-Probe}"}})"));
    QVERIFY(write_bytes(profile_directory(damaged->id) / "dictionary_settings.json",
                        R"({"frequencySortDictionary":"Probe"})"));
    const auto unrelated =
        profiles.create_profile("Unrelated", ContentLanguage::japanese, first.id).profile;
    QVERIFY(unrelated);
    QVERIFY(write_bytes(
        profile_directory(unrelated->id) / "dictionary_config.json",
        R"({"termDictionaries":[{"fileName":"Other","isEnabled":true,"order":9}],"frequencyDictionaries":[],"pitchDictionaries":[]})"));
    QVERIFY(write_bytes(profile_directory(unrelated->id) / "collapsed.json", R"(["Other"])"));
    std::filesystem::remove(profile_directory(unrelated->id) / "anki_config.json");
    std::filesystem::remove(profile_directory(unrelated->id) / "dictionary_settings.json");
    QVERIFY(!profiles.set_active_profile(unrelated->id));

    const auto damaged_files = profile_files(damaged->id);
    const auto unrelated_files = profile_files(unrelated->id);
    const auto anki_of = [](const std::string& id) {
        return QJsonDocument::fromJson(profile_files(id)["anki_config.json"]);
    };
    const auto back = [&anki_of](const std::string& id) {
        return anki_of(id)["fieldMappings"]["Back"].toString().toStdString();
    };
    const auto sorted_by = [](const std::string& id) {
        return niratan::settings::SettingsStore(niratan::storage::data_root())
            .load_dictionary(id)
            ->frequency_sort_dictionary;
    };

    DictionarySettingsViewModel model;
    model.refresh();
    QSignalSpy checked(&model, &DictionarySettingsViewModel::updateCheckFinished);
    model.checkForUpdates();
    QTRY_COMPARE(checked.count(), 1);
    NIRATAN_SETUP(update_one(model, QStringLiteral("Frequency")));
    const auto failure = QStringLiteral("Probe: Could not save dictionary settings");
    config.frequency_dictionaries.front().file_name = "New";
    for (const auto& id : {first.id, copy->id}) {
        QCOMPARE(saved_config(id), std::optional(config));
        QCOMPARE(sorted_by(id), std::optional<std::string>("New"));
        QCOMPARE(load_collapsed_dictionaries(profile_directory(id) / "collapsed.json"),
                 (std::set<std::string>{"Other", "Probe"}));
        QCOMPARE(back(id), mapping);
    }
    QCOMPARE(model.error(), failure);

    NIRATAN_SETUP(update_one(model, QStringLiteral("Term")));
    config.term_dictionaries.at(1).file_name = "New";
    const std::string renamed = "{single-glossary-New-brief}{single-glossary-new}";
    for (const auto& id : {first.id, copy->id}) {
        QCOMPARE(saved_config(id), std::optional(config));
        QCOMPARE(load_collapsed_dictionaries(profile_directory(id) / "collapsed.json"),
                 (std::set<std::string>{"New", "Other"}));
        QCOMPARE(back(id), renamed);
        QCOMPARE(anki_of(id)["tags"].toString(), QStringLiteral("kept"));
    }
    QCOMPARE(model.error(), failure);
    QCOMPARE(profile_files(damaged->id), damaged_files);
    QCOMPARE(profile_files(unrelated->id), unrelated_files);
    // The global file repeats the default profile's mappings.
    QFile global(niratan::storage::data_root() / "anki_config.json");
    QVERIFY(global.open(QIODevice::ReadOnly));
    QCOMPARE(QJsonDocument::fromJson(global.readAll())["fieldMappings"]["Back"].toString(),
             QString::fromStdString(renamed));
}

// A damaged list of the active profile is not replaced by the one shown for it.
void DictionarySettingsViewModelTest::renamed_update_leaves_a_damaged_active_config() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    NIRATAN_SETUP(serve_renamed_update(fixture, http));
    for (const char* name : {"dictionary_config.json", "collapsed.json"}) {
        QVERIFY(write_bytes(profile_directory("default-ja") / name, "[\"Probe\", 1"));
    }
    QVERIFY(write_bytes(profile_directory("default-ja") / "anki_config.json",
                        R"({"fieldMappings":{"Back":"{single-glossary-Probe}"}})"));
    const auto files = profile_files("default-ja");
    DictionarySettingsViewModel model;
    model.refresh();
    QSignalSpy checked(&model, &DictionarySettingsViewModel::updateCheckFinished);
    model.checkForUpdates();
    QTRY_COMPARE(checked.count(), 1);
    NIRATAN_SETUP(update_one(model, QStringLiteral("Term")));
    QCOMPARE(model.error(), QStringLiteral("Probe: Could not save dictionary settings"));
    QCOMPARE(profile_files("default-ja"), files);
}

// The page and its view model go while the archive is being imported.
void DictionarySettingsViewModelTest::renamed_update_finishes_after_its_page_is_left() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    NIRATAN_SETUP(serve_renamed_update(fixture, http));
    ProfileRepository profiles(niratan::storage::data_root());
    const auto active = profiles.active_profile();
    QVERIFY(
        save_collapsed_dictionaries(profile_directory(active.id) / "collapsed.json", {"Probe"}));
    const auto copy = profiles.create_profile("Copy", ContentLanguage::japanese, active.id).profile;
    QVERIFY(copy);

    auto model = std::make_unique<DictionarySettingsViewModel>();
    model->refresh();
    QSignalSpy checked(model.get(), &DictionarySettingsViewModel::updateCheckFinished);
    model->checkForUpdates();
    QTRY_COMPARE(checked.count(), 1);
    // Queued before the import starts, so it runs before the import's result.
    connect(model.get(), &DictionarySettingsViewModel::operationChanged, this, [this, &model] {
        if (model->currentImport().startsWith(QStringLiteral("Importing"))) {
            QMetaObject::invokeMethod(this, [&model] { model.reset(); }, Qt::QueuedConnection);
        }
    });
    QVariantList term = model->updateCandidates();
    term.removeIf([](const QVariant& candidate) {
        return candidate.toMap().value("type").toString() != QStringLiteral("Term");
    });
    model->updateDictionaries(term);
    QTRY_VERIFY(!model);
    const auto installed = niratan::storage::dictionaries_root() / "Term";
    QTRY_VERIFY(std::filesystem::exists(installed / "New"));
    QTRY_VERIFY(!std::filesystem::exists(installed / "Probe"));
    for (const auto& id : {active.id, copy->id}) {
        QCOMPARE(load_collapsed_dictionaries(profile_directory(id) / "collapsed.json"),
                 (std::set<std::string>{"New"}));
    }
}

// Whatever stops the update midway, no reference names a missing dictionary.
void DictionarySettingsViewModelTest::references_follow_the_new_title_before_the_old_copy_goes() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionaryHttpFixture http;
    QVERIFY(http.listen(QHostAddress::LocalHost, 0));
    NIRATAN_SETUP(serve_renamed_update(fixture, http));
    const auto collapsed = profile_directory("default-ja") / "collapsed.json";
    QVERIFY(save_collapsed_dictionaries(collapsed, {"Probe"}));
    DictionarySettingsViewModel model;
    model.refresh();
    QSignalSpy checked(&model, &DictionarySettingsViewModel::updateCheckFinished);
    model.checkForUpdates();
    QTRY_COMPARE(checked.count(), 1);

    using std::filesystem::perms;
    const auto old_copy = niratan::storage::dictionaries_root() / "Term/Probe";
    std::filesystem::permissions(old_copy, perms::owner_read | perms::owner_exec);
    const auto writable =
        qScopeGuard([&old_copy] { std::filesystem::permissions(old_copy, perms::owner_all); });
    NIRATAN_SETUP(update_one(model, QStringLiteral("Term")));
    QCOMPARE(model.error(), QStringLiteral("Probe: Could not remove the old dictionary"));
    QVERIFY(std::filesystem::exists(old_copy));
    QCOMPARE(load_collapsed_dictionaries(collapsed), (std::set<std::string>{"New"}));
    const auto config = saved_config("default-ja");
    QVERIFY(config);
    QCOMPARE(config->term_dictionaries.front().file_name, std::string("New"));
}

// A command's newer resolved state and stored config cannot be replaced by the
// initial read that was already in flight.
void DictionarySettingsViewModelTest::a_late_open_result_cannot_override_a_mutation() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionarySettingsViewModel model;
    QSignalSpy changed(&model, &DictionarySettingsViewModel::rowsChanged);
    model.openAsync();
    QTRY_COMPARE(model.rows().size(), qsizetype(1));

    model.openAsync();
    model.setEnabled(QStringLiteral("Probe"), false);
    QVERIFY(!row_enabled(model.rows(), 0));
    QTRY_VERIFY(model.findChildren<QFutureWatcherBase*>().isEmpty());
    QVERIFY(!row_enabled(model.rows(), 0));
    const auto config = saved_config("default-ja");
    QVERIFY(config.has_value());
    QVERIFY(!config->term_dictionaries.front().is_enabled);
    QCOMPARE(changed.count(), 2);
}

// The enable flag changes in the selected list only and is saved.
void DictionarySettingsViewModelTest::enabling_a_title_writes_the_config() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionarySettingsViewModel model;
    model.refresh();

    model.setEnabled(QStringLiteral("Probe"), false);
    const auto config = saved_config("default-ja");
    QVERIFY(config.has_value());
    QCOMPARE(config->term_dictionaries.size(), std::size_t(1));
    QCOMPARE(config->term_dictionaries.front().file_name, std::string("Probe"));
    QCOMPARE(config->term_dictionaries.front().is_enabled, false);
    QCOMPARE(config->term_dictionaries.front().order, std::int64_t(0));
    QCOMPARE(config->frequency_dictionaries.size(), std::size_t(1));
    QCOMPARE(config->frequency_dictionaries.front().is_enabled, true);
    QCOMPARE(row_enabled(model.rows(), 0), false);

    model.setEnabled(QStringLiteral("Probe"), true);
    const auto enabled = saved_config("default-ja");
    QVERIFY(enabled.has_value());
    QVERIFY(enabled->term_dictionaries.front().is_enabled);
    QVERIFY(row_enabled(model.rows(), 0));
}

// Only term entries carry a category.
void DictionarySettingsViewModelTest::a_category_change_is_term_only() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionarySettingsViewModel model;
    model.refresh();

    model.setCategory(QStringLiteral("Probe"), QStringLiteral("monolingual"));
    auto config = saved_config_object("default-ja");
    QVERIFY(config.has_value());
    QCOMPARE(
        config->value("termDictionaries").toArray().at(0).toObject().value("category").toString(),
        QStringLiteral("monolingual"));

    model.selectType(QStringLiteral("Frequency"));
    model.setCategory(QStringLiteral("Probe"), QStringLiteral("bilingual"));
    config = saved_config_object("default-ja");
    QVERIFY(config.has_value());
    QCOMPARE(
        config->value("termDictionaries").toArray().at(0).toObject().value("category").toString(),
        QStringLiteral("monolingual"));
    QVERIFY(
        !config->value("frequencyDictionaries").toArray().at(0).toObject().contains("category"));
}

// With Probe configured, importing Second appends it at order 1;
// destinationOffset moves Probe after Second and the selected list is
// renumbered; a move onto itself changes nothing.
void DictionarySettingsViewModelTest::moving_reorders_and_renumbers_the_selected_list() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    const auto second_zip = path_in(fixture.data, "second.zip");
    write_stored_zip(second_zip,
                     {{"index.json", minimal_index(QStringLiteral("Second"))},
                      {"term_bank_1.json", kSecondTermBank}});

    const auto default_directory = profile_directory("default-ja");
    QVERIFY(!default_directory.empty());
    QVERIFY(write_bytes(
        default_directory / "dictionary_config.json",
        R"({"termDictionaries":[{"fileName":"Probe","isEnabled":true,"order":0}],"frequencyDictionaries":[],"pitchDictionaries":[]})"));

    DictionarySettingsViewModel model;
    model.refresh();
    model.importFiles({QUrl::fromLocalFile(QString::fromStdString(second_zip.string()))});

    QCOMPARE(model.rows().size(), qsizetype(2));
    QCOMPARE(row_text(model.rows(), 0), QStringLiteral("Probe"));
    QCOMPARE(row_text(model.rows(), 1), QStringLiteral("Second"));
    QVERIFY(row_enabled(model.rows(), 0));
    QVERIFY(row_enabled(model.rows(), 1));
    auto imported = saved_config("default-ja");
    QVERIFY(imported.has_value());
    QCOMPARE(imported->term_dictionaries.size(), std::size_t(2));
    QCOMPARE(imported->term_dictionaries.at(0).file_name, std::string("Probe"));
    QCOMPARE(imported->term_dictionaries.at(0).order, std::int64_t(0));
    QVERIFY(imported->term_dictionaries.at(0).is_enabled);
    QCOMPARE(imported->term_dictionaries.at(1).file_name, std::string("Second"));
    QCOMPARE(imported->term_dictionaries.at(1).order, std::int64_t(1));
    QVERIFY(imported->term_dictionaries.at(1).is_enabled);

    model.move(QStringLiteral("Probe"), QStringLiteral("Second"));
    QCOMPARE(model.rows().size(), qsizetype(2));
    QCOMPARE(row_text(model.rows(), 0), QStringLiteral("Second"));
    QCOMPARE(row_text(model.rows(), 1), QStringLiteral("Probe"));
    auto config = saved_config("default-ja");
    QVERIFY(config.has_value());
    QCOMPARE(config->term_dictionaries.size(), std::size_t(2));
    QCOMPARE(config->term_dictionaries.at(0).file_name, std::string("Second"));
    QCOMPARE(config->term_dictionaries.at(0).order, std::int64_t(0));
    QCOMPARE(config->term_dictionaries.at(1).file_name, std::string("Probe"));
    QCOMPARE(config->term_dictionaries.at(1).order, std::int64_t(1));

    const auto before = saved_config_object("default-ja");
    model.move(QStringLiteral("Second"), QStringLiteral("Second"));
    QCOMPARE(saved_config_object("default-ja"), before);
}

// Delete removes every reference but only the selected type's directory.
void DictionarySettingsViewModelTest::removing_deletes_only_the_selected_type() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    DictionarySettingsViewModel model;
    model.refresh();

    const auto types = niratan::storage::dictionaries_root();
    QVERIFY(std::filesystem::exists(types / "Term" / "Probe"));
    QVERIFY(std::filesystem::exists(types / "Frequency" / "Probe"));

    model.remove(QStringLiteral("Probe"));

    QVERIFY(!std::filesystem::exists(types / "Term" / "Probe"));
    QVERIFY(std::filesystem::exists(types / "Frequency" / "Probe"));
    QVERIFY(model.rows().isEmpty());

    const auto config = saved_config("default-ja");
    QVERIFY(config.has_value());
    QVERIFY(config->term_dictionaries.empty());
    QCOMPARE(config->frequency_dictionaries.size(), std::size_t(1));
    QCOMPARE(config->frequency_dictionaries.front().file_name, std::string("Probe"));
    QCOMPARE(config->frequency_dictionaries.front().is_enabled, true);
    QCOMPARE(config->frequency_dictionaries.front().order, std::int64_t(0));
}

// A non-default profile disables unconfigured dictionaries until an import
// enables its own.
void DictionarySettingsViewModelTest::importing_into_a_non_default_profile_enables_and_saves() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    std::string english_id;
    NIRATAN_SETUP(activate_english_profile(english_id));

    DictionarySettingsViewModel model;
    model.refresh();
    QCOMPARE(model.rows().size(), qsizetype(1));
    QCOMPARE(row_text(model.rows(), 0), QStringLiteral("Probe"));
    QVERIFY(!row_enabled(model.rows(), 0));

    const auto second_zip = path_in(fixture.data, "second.zip");
    write_stored_zip(second_zip,
                     {{"index.json", minimal_index(QStringLiteral("Second"))},
                      {"term_bank_1.json", kSecondTermBank}});
    model.importFiles({QUrl::fromLocalFile(QString::fromStdString(second_zip.string()))});

    const auto config = saved_config(english_id);
    QVERIFY(config.has_value());
    bool found_second = false;
    bool found_probe = false;
    for (const auto& entry : config->term_dictionaries) {
        if (entry.file_name == "Second") {
            found_second = true;
            QVERIFY(entry.is_enabled);
            QCOMPARE(entry.order, std::int64_t(0));
        } else if (entry.file_name == "Probe") {
            found_probe = true;
            QVERIFY(!entry.is_enabled);
            QCOMPARE(entry.order, std::int64_t(0));
        }
    }
    QVERIFY(found_second);
    QVERIFY(found_probe);
    QCOMPARE(model.rows().size(), qsizetype(2));
    bool second_row = false;
    bool probe_row = false;
    for (const QVariant& value : model.rows()) {
        const QVariantMap row = value.toMap();
        if (row.value(QStringLiteral("title")) == QStringLiteral("Second")) {
            second_row = true;
            QVERIFY(row.value(QStringLiteral("enabled")).toBool());
        } else if (row.value(QStringLiteral("title")) == QStringLiteral("Probe")) {
            probe_row = true;
            QVERIFY(!row.value(QStringLiteral("enabled")).toBool());
        }
    }
    QVERIFY(second_row);
    QVERIFY(probe_row);
}

// Every failure is collected; a success in the same call is still enabled.
void DictionarySettingsViewModelTest::import_failures_are_reported() {
    Fixture fixture;
    QVERIFY(fixture.imported);
    const auto text_file = path_in(fixture.data, "not-a-dictionary.txt");
    QVERIFY(write_bytes(text_file, "not a zip"));

    DictionarySettingsViewModel model;
    model.refresh();
    model.importFiles({QUrl::fromLocalFile(QString::fromStdString(text_file.string()))});
    QVERIFY(model.error().contains(QStringLiteral("Failed to import dictionary")));
    QVERIFY(model.error().contains(QStringLiteral("not-a-dictionary.txt")));
    QVERIFY(!saved_config("default-ja").has_value());
    QCOMPARE(model.rows().size(), qsizetype(1));
    QCOMPARE(row_text(model.rows(), 0), QStringLiteral("Probe"));

    const auto second_zip = path_in(fixture.data, "second.zip");
    write_stored_zip(second_zip,
                     {{"index.json", minimal_index(QStringLiteral("Second"))},
                      {"term_bank_1.json", kSecondTermBank}});
    model.importFiles({QUrl::fromLocalFile(QString::fromStdString(second_zip.string())),
                       QUrl::fromLocalFile(QString::fromStdString(text_file.string()))});
    QVERIFY(model.error().contains(QStringLiteral("Some dictionaries could not be imported")));
    QVERIFY(model.error().contains(QStringLiteral("not-a-dictionary.txt")));

    const auto config = saved_config("default-ja");
    QVERIFY(config.has_value());
    bool found_second = false;
    for (const auto& entry : config->term_dictionaries) {
        if (entry.file_name == "Second") {
            found_second = true;
            QVERIFY(entry.is_enabled);
        }
    }
    QVERIFY(found_second);
    QCOMPARE(model.rows().size(), qsizetype(2));
}

QTEST_GUILESS_MAIN(DictionarySettingsViewModelTest)
#include "tst_dictionary_settings_view_model.moc"
