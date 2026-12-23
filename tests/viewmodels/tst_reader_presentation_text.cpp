// SPDX-License-Identifier: GPL-3.0-or-later
//
// The reader overlays' text.
//
// The pure functions run under a German default locale, so a decimal comma or a
// grouping dot in the output means host formatting leaked in: plain integers and
// percentages are written without grouping.
//
// The view model half opens a two-chapter book whose navigation document
// lists both chapters, so the table-of-contents chapter ranges are the ten
// and eight characters of the two spine items and differ from the book
// total of eighteen.

#include "viewmodels/reader/reader_presentation.h"
#include "viewmodels/reader/reader_view_model.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSignalSpy>
#include <QUrl>
#include <QTest>

#include <zip.h>

#include <filesystem>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "../reader/reader_book_fixture.h"
#include "data_root.h"
#include "models/profiles/reader_settings.h"
#include "services/profiles/profile_repository.h"
#include "services/settings/settings_store.h"
#include "services/storage/app_paths.h"
#include "../support/statistics_settings.h"
#include "../support/reader_import.h"

namespace presentation = niratan::viewmodels::reader_presentation;
using niratan::test::complete_restore;
using niratan::test::revision;
using niratan::viewmodels::ReaderViewModel;

class ReaderPresentationTextTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();

    void parse_jump_count_follows_swift_int();

    void view_model_progress_text();
    void view_model_progress_text_counts_measured_pages();
    void view_model_jump_to_display_count();
    void view_model_english_jump_uses_raw_characters();

   private:
    bool save_reader(const niratan::profiles::ReaderProfileSettings& settings);
    void jump_and_restore(int character);
    void send_page(int index, int count);

    niratan::test::TempDataRoot data_root_;
    ReaderViewModel* reader_ = nullptr;
    QString folder_;
    std::optional<niratan::profiles::ReaderProfileSettings> saved_;
};

namespace {

const QString kTitle = QStringLiteral("表示の本");

bool write_nav_epub(const std::filesystem::path& path) {
    const std::string opf =
        R"XML(<package xmlns="http://www.idpf.org/2007/opf" version="3.0">
    <metadata xmlns:dc="http://purl.org/dc/elements/1.1/">
        <dc:title>表示の本</dc:title>
    </metadata>
    <manifest>
        <item id="nav" href="nav.xhtml" media-type="application/xhtml+xml" properties="nav"/>
        <item id="first" href="first.xhtml" media-type="application/xhtml+xml"/>
        <item id="second" href="second.xhtml" media-type="application/xhtml+xml"/>
    </manifest>
    <spine>
        <itemref idref="first"/>
        <itemref idref="second"/>
    </spine>
</package>
)XML";
    const std::string nav =
        R"XML(<html xmlns="http://www.w3.org/1999/xhtml" xmlns:epub="http://www.idpf.org/2007/ops"><body>
<nav epub:type="toc"><ol>
<li><a href="first.xhtml">第一章</a></li>
<li><a href="second.xhtml">第二章</a></li>
</ol></nav>
</body></html>
)XML";
    const auto chapter = [](const std::string& text) {
        return "<html><body><p>" + text + "</p></body></html>";
    };
    const std::string first = chapter("あいうえおかきくけこ");
    const std::string second = chapter("さしすせそたちつ");
    const std::pair<const char*, std::string_view> entries[]{
        {"mimetype", "application/epub+zip"},
        {"META-INF/container.xml",
         R"XML(<container xmlns="urn:oasis:names:tc:opendocument:xmlns:container" version="1.0">
    <rootfiles>
        <rootfile full-path="book.opf" media-type="application/oebps-package+xml"/>
    </rootfiles>
</container>
)XML"},
        {"book.opf", opf},
        {"nav.xhtml", nav},
        {"first.xhtml", first},
        {"second.xhtml", second},
    };
    return niratan::test::write_zip(path, entries);
}

bool write_global_settings(bool statistics_enabled) {
    return niratan::test::write_statistics_settings(statistics_enabled, QStringLiteral("Off"));
}

niratan::profiles::ReaderProfileSettings base_settings() {
    auto settings = niratan::profiles::default_reader_settings();
    settings.continuous_mode = false;
    settings.show_progress = true;
    settings.show_chapter_progress = true;
    settings.progress_count = "Characters";
    settings.show_percentage = true;
    settings.show_progress_top = true;
    settings.show_reading_speed = true;
    settings.show_reading_time = true;
    return settings;
}

}  // namespace

void ReaderPresentationTextTest::initTestCase() {
    QLocale::setDefault(QLocale(QLocale::German, QLocale::Germany));
    QVERIFY(data_root_.isValid());
    QVERIFY(write_global_settings(true));
    QVERIFY(save_reader(base_settings()));

    const auto source = std::filesystem::path(data_root_.path().toStdString()) / "nav.epub";
    QVERIFY(write_nav_epub(source));
    reader_ = ReaderViewModel::instance();
    QVERIFY(niratan::test::import_and_open(
        *reader_, QUrl::fromLocalFile(QString::fromStdString(source.string()))));
    folder_ = reader_->book_folder();
    QVERIFY(!folder_.isEmpty());
    QCOMPARE(reader_->chapter_count(), 2);
    reader_->setReaderActive(true);
    complete_restore(*reader_);
    QVERIFY(!reader_->restoring());
}

bool ReaderPresentationTextTest::save_reader(
    const niratan::profiles::ReaderProfileSettings& settings) {
    auto store = niratan::settings::SettingsStore::create();
    if (!store) {
        return false;
    }
    // The model only reports a reload that changed something, and a changed
    // layout reloads the chapter, which the page would answer with a restore.
    const bool live = reader_ != nullptr && reader_->has_book() && saved_ != settings;
    saved_ = settings;
    QSignalSpy changed(ReaderViewModel::instance(), &ReaderViewModel::settingsChanged);
    if (store->save_active_reader(settings) != niratan::settings::StoreError::none) {
        return false;
    }
    if (live && !changed.wait(5000)) {
        return false;
    }
    if (reader_ != nullptr && reader_->restoring()) {
        complete_restore(*reader_);
    }
    return true;
}

void ReaderPresentationTextTest::jump_and_restore(int character) {
    reader_->jumpToCharacter(character);
    complete_restore(*reader_);
}

void ReaderPresentationTextTest::send_page(int index, int count) {
    reader_->message(QStringLiteral("pageChanged"),
                     QString::fromUtf8(QJsonDocument(QJsonObject{{"token", revision(*reader_)},
                                                                 {"pageIndex", index},
                                                                 {"pageCount", count}})
                                           .toJson(QJsonDocument::Compact)));
}

// The Jump to alert accepts an integer count >= 0.
void ReaderPresentationTextTest::parse_jump_count_follows_swift_int() {
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("12")), std::optional<int>(12));
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("0")), std::optional<int>(0));
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("+7")), std::optional<int>(7));
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("-0")), std::optional<int>(0));
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("007")), std::optional<int>(7));

    QCOMPARE(presentation::parse_jump_count(QString()), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral(" 5")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("5 ")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("-1")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("1.5")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("abc")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("+")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("-")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("１２")), std::nullopt);
    QCOMPARE(presentation::parse_jump_count(QStringLiteral("99999999999999999999")), std::nullopt);
}

// progressString from the open book: the book total is 18 and the chapter
// line uses the table-of-contents range (10, then 8), not the book.
void ReaderPresentationTextTest::view_model_progress_text() {
    QVERIFY(save_reader(base_settings()));
    jump_and_restore(0);
    QCOMPARE(reader_->progress_text(), QStringLiteral("0 / 18 0.00% (0 / 10 0.00%)"));

    reader_->updateChapterProgress(0.5);
    QCOMPARE(reader_->progress_text(), QStringLiteral("5 / 18 27.78% (5 / 10 50.00%)"));

    jump_and_restore(12);
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->progress_text(), QStringLiteral("12 / 18 66.67% (2 / 8 25.00%)"));
}

// Both page progress lines come from measured pages only. The first spine reports
// page 2 of 3, then the second page 2 of 2: the book has five measured pages and
// the chapter lines follow the table-of-contents ranges, which here match the
// spines.
void ReaderPresentationTextTest::view_model_progress_text_counts_measured_pages() {
    auto settings = base_settings();
    settings.progress_count = "Pages";
    settings.continuous_mode = false;
    settings.show_progress_top = true;
    QVERIFY(save_reader(settings));

    jump_and_restore(5);
    send_page(2, 3);
    QCOMPARE(reader_->progress_text(), QStringLiteral("2 of 3 27.78% (2 of 3 50.00%)"));

    jump_and_restore(12);
    send_page(2, 2);
    QCOMPARE(reader_->progress_text(), QStringLiteral("5 of 5 66.67% (2 of 2 25.00%)"));
}

// Go: a valid count jumps to its raw character; anything else changes nothing.
void ReaderPresentationTextTest::view_model_jump_to_display_count() {
    jump_and_restore(0);
    QCOMPARE(reader_->character_offset(), 0);

    QVERIFY(!reader_->jumpToDisplayCount(QStringLiteral("abc")));
    QVERIFY(!reader_->jumpToDisplayCount(QStringLiteral("-1")));
    QVERIFY(!reader_->jumpToDisplayCount(QString()));
    QVERIFY(!reader_->restoring());
    QCOMPARE(reader_->chapter_index(), 0);
    QCOMPARE(reader_->character_offset(), 0);

    QVERIFY(reader_->jumpToDisplayCount(QStringLiteral("12")));
    complete_restore(*reader_);
    QCOMPARE(reader_->chapter_index(), 1);
    QCOMPARE(reader_->character_offset(), 12);

    QVERIFY(reader_->jumpToDisplayCount(QStringLiteral("5")));
    complete_restore(*reader_);
    QCOMPARE(reader_->chapter_index(), 0);
    QCOMPARE(reader_->character_offset(), 5);
}

// Go converts the entered word count to raw characters: under an English profile
// two words are ten raw characters.
void ReaderPresentationTextTest::view_model_english_jump_uses_raw_characters() {
    auto repository = niratan::profiles::ProfileRepository::at_data_root();
    QVERIFY(repository.has_value());
    const auto created = repository->create_profile(
        "English", niratan::profiles::ContentLanguage::english, std::nullopt);
    QVERIFY(created.profile.has_value());
    QVERIFY(!repository->set_active_profile(created.profile->id).has_value());
    QTRY_VERIFY(reader_->english_content());
    if (reader_->restoring()) {
        complete_restore(*reader_);
    }

    jump_and_restore(0);
    QVERIFY(reader_->jumpToDisplayCount(QStringLiteral("2")));
    complete_restore(*reader_);
    QCOMPARE(reader_->character_offset(), 10);
}

QTEST_GUILESS_MAIN(ReaderPresentationTextTest)

#include "tst_reader_presentation_text.moc"
