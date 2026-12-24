// SPDX-License-Identifier: GPL-3.0-or-later
//
// The bookshelf's search field, inline shelf rename, scroll position, selection
// and New Shelf dialog.
//
// The library has three books: "Alpha", "Beta" shown as "Gamma", and "Zeta"
// shown as "Delta", so a query can match either the stored or the displayed
// title. "Shelf A" holds Alpha and "Other" holds Beta.

#include "models/books/book.h"
#include "services/books/book_storage.h"
#include "services/storage/app_paths.h"
#include "viewmodels/library/library_view_model.h"

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QVariantMap>
#include <QTest>
#include <QtWebEngineQuick/QtWebEngineQuick>

#include <clocale>
#include <functional>
#include <memory>

#include "data_root.h"
#include "../support/click_ready.h"
#include "../support/quick_items.h"
#include "../support/qml_test_app.h"

using niratan::books::BookMetadata;
using niratan::books::BookShelf;
using niratan::books::BookStorage;
using niratan::viewmodels::LibraryViewModel;

namespace {

bool add_book(const BookStorage& storage, const std::string& folder, const std::string& title,
              const std::string& renamed) {
    BookMetadata book;
    book.id = "ID-" + folder;
    book.folder = folder;
    book.title = title;
    if (!renamed.empty()) {
        book.renamed_title = renamed;
    }
    return storage.save_metadata(book);
}

using niratan::test::items_named;

}  // namespace

class LibraryViewsTest : public QObject {
    Q_OBJECT

   private slots:
    void initTestCase();
    void cleanup();

    void search_narrows_the_shelf_and_marks_it_filtered();
    void inline_rename_commits_and_cancels();
    void a_changed_book_leaves_the_shelf_where_it_was();
    void another_shelf_starts_without_a_selection();
    void a_taken_shelf_name_keeps_the_dialog_open();

   private:
    QQuickItem* with_text(const QString& text) const;
    void click(QQuickItem* item, Qt::MouseButton button = Qt::LeftButton);
    bool show_page(const QUrl& url, int width, int height);
    QQuickItem* named(const QString& name) const;
    QList<QQuickItem*> named_items(const QString& name) const;
    QQuickItem* shelf_row(const QString& name) const;
    QStringList shelf_names() const;
    QStringList grid_titles() const;
    QQuickItem* visible_name_field() const;
    bool begin_rename(const QString& name);

    niratan::test::TempDataRoot data_root_;
    QQmlEngine engine_;
    std::unique_ptr<QQuickWindow> window_;
    std::unique_ptr<QObject> object_;
    QQuickItem* page_ = nullptr;
};

void LibraryViewsTest::initTestCase() {
    QVERIFY(data_root_.isValid());
    const BookStorage storage(niratan::storage::data_root());
    QVERIFY(add_book(storage, "alpha", "Alpha", ""));
    QVERIFY(add_book(storage, "beta", "Beta", "Gamma"));
    QVERIFY(add_book(storage, "zeta", "Zeta", "Delta"));
    QVERIFY(storage.save_shelves(
        {BookShelf{"Shelf A", {"ID-alpha"}}, BookShelf{"Other", {"ID-beta"}}}));
}

void LibraryViewsTest::cleanup() {
    window_.reset();
    object_.reset();
    page_ = nullptr;
}

bool LibraryViewsTest::show_page(const QUrl& url, int width, int height) {
    window_ = std::make_unique<QQuickWindow>();
    window_->resize(width, height);
    QQmlComponent component(&engine_, url);
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    object_.reset(component.beginCreate(engine_.rootContext()));
    auto* item = qobject_cast<QQuickItem*>(object_.get());
    if (item == nullptr) {
        return false;
    }
    object_.release();
    item->setParent(window_.get());
    item->setParentItem(window_->contentItem());
    item->setSize(QSizeF(width, height));
    component.completeCreate();
    if (component.isError()) {
        qWarning() << component.errors();
        return false;
    }
    page_ = item;
    window_->show();
    return QTest::qWaitForWindowExposed(window_.get());
}

QList<QQuickItem*> LibraryViewsTest::named_items(const QString& name) const {
    return items_named(window_ ? window_->contentItem() : nullptr, name);
}

QQuickItem* LibraryViewsTest::named(const QString& name) const {
    const auto found = named_items(name);
    return found.isEmpty() ? nullptr : found.first();
}

QQuickItem* LibraryViewsTest::shelf_row(const QString& name) const {
    const auto rows = named_items(QStringLiteral("libraryCustomShelfRow"));
    for (QQuickItem* row : rows) {
        if (row->property("modelData").toMap().value(QStringLiteral("name")).toString() == name) {
            return row;
        }
    }
    return nullptr;
}

QStringList LibraryViewsTest::shelf_names() const {
    auto* model = page_ ? page_->findChild<LibraryViewModel*>() : nullptr;
    if (model == nullptr) {
        return {};
    }
    QStringList names;
    for (const QVariant& row : model->shelves()) {
        names.append(row.toMap().value(QStringLiteral("name")).toString());
    }
    return names;
}

QStringList LibraryViewsTest::grid_titles() const {
    QStringList titles;
    if (page_ == nullptr) {
        return titles;
    }
    for (const QVariant& row : page_->property("displayedBooks").toList()) {
        titles.append(row.toMap().value(QStringLiteral("title")).toString());
    }
    return titles;
}

QQuickItem* LibraryViewsTest::visible_name_field() const {
    for (QQuickItem* field : named_items(QStringLiteral("libraryShelfNameField"))) {
        if (field->isVisible()) {
            return field;
        }
    }
    return nullptr;
}

bool LibraryViewsTest::begin_rename(const QString& name) {
    auto* row = shelf_row(name);
    if (row == nullptr || !QMetaObject::invokeMethod(row, "contextMenuRequested")) {
        return false;
    }
    auto* rename = named(QStringLiteral("libraryRenameShelfItem"));
    if (rename == nullptr) {
        return false;
    }
    return QTest::qWaitFor([rename] { return rename->property("visible").toBool(); }) &&
        QMetaObject::invokeMethod(rename, "triggered");
}

void LibraryViewsTest::search_narrows_the_shelf_and_marks_it_filtered() {
    QVERIFY(show_page(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")),
                      1100, 720));
    auto* grid = named(QStringLiteral("libraryBookGrid"));
    auto* field = named(QStringLiteral("librarySearchField"));
    QVERIFY(grid);
    QVERIFY(field);
    const QStringList all = grid_titles();
    QCOMPARE(all.size(), 3);
    QCOMPARE(grid->property("count").toInt(), 3);
    QVERIFY(grid->property("reorderEnabled").toBool());

    field->setProperty("text", QStringLiteral("  ga  "));
    QTRY_COMPARE(grid_titles(), (QStringList{"Gamma"}));
    QCOMPARE(grid->property("count").toInt(), 1);
    QVERIFY(!grid->property("reorderEnabled").toBool());

    // "Zeta" is the stored title of the book shown as "Delta".
    field->setProperty("text", QStringLiteral("zeta"));
    QTRY_COMPARE(grid_titles(), (QStringList{"Delta"}));

    // Selection keeps the query and the filter; the field returns afterwards.
    const auto click = [&](QQuickItem* item) {
        QVERIFY(item != nullptr);
        QTest::mouseClick(window_.get(), Qt::LeftButton, Qt::NoModifier,
                          item->mapToScene(item->boundingRect().center()).toPoint());
    };
    click(named(QStringLiteral("selectBooksButton")));
    QTRY_VERIFY(!field->isVisible());
    QCOMPARE(grid_titles(), (QStringList{"Delta"}));
    QQuickItem* done = nullptr;
    QTRY_VERIFY((done = named(QStringLiteral("selectionDoneButton"))) && done->isVisible());
    click(done);
    QTRY_VERIFY(field->isVisible());
    QCOMPARE(field->property("text").toString(), QStringLiteral("zeta"));

    field->setProperty("text", QString());
    QTRY_COMPARE(grid_titles(), all);
    QVERIFY(grid->property("reorderEnabled").toBool());
}

void LibraryViewsTest::inline_rename_commits_and_cancels() {
    QVERIFY(show_page(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")),
                      1100, 720));
    auto* model = page_->findChild<LibraryViewModel*>();
    auto* column = named(QStringLiteral("libraryShelfColumn"));
    QVERIFY(model);
    QVERIFY(column);
    QVERIFY(column->property("shelfDraggingEnabled").toBool());

    auto* row = shelf_row(QStringLiteral("Shelf A"));
    QVERIFY(row);
    QMetaObject::invokeMethod(row, "clicked");
    QTRY_COMPARE(model->selected_shelf(), QStringLiteral("shelf:Shelf A"));

    // A double click starts the same inline editor.
    row = shelf_row(QStringLiteral("Shelf A"));
    QVERIFY(row);
    const QPoint row_point =
        row->mapToScene(QPointF(row->width() / 2, row->height() / 2)).toPoint();
    QTest::mouseDClick(window_.get(), Qt::LeftButton, Qt::NoModifier, row_point);
    QTRY_VERIFY(visible_name_field());
    auto* editor = visible_name_field();
    QVERIFY(editor);
    QCOMPARE(editor->property("text").toString(), QStringLiteral("Shelf A"));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_VERIFY(!visible_name_field());

    QVERIFY(begin_rename(QStringLiteral("Shelf A")));
    editor = visible_name_field();
    QVERIFY(editor);
    QCOMPARE(editor->property("text").toString(), QStringLiteral("Shelf A"));
    QCOMPARE(editor->property("placeholderText").toString(), QStringLiteral("Shelf name"));
    QTRY_VERIFY(editor->property("activeFocus").toBool());
    QVERIFY(shelf_row(QStringLiteral("Shelf A"))->property("editing").toBool());
    QVERIFY(!column->property("shelfDraggingEnabled").toBool());

    editor->setProperty("text", QStringLiteral("Shelf B"));
    QTest::keyClick(window_.get(), Qt::Key_Return);
    QTRY_VERIFY(shelf_names().contains(QStringLiteral("Shelf B")));
    QVERIFY(!shelf_names().contains(QStringLiteral("Shelf A")));
    QTRY_COMPARE(model->selected_shelf(), QStringLiteral("shelf:Shelf B"));
    QTRY_VERIFY(column->property("shelfDraggingEnabled").toBool());

    QVERIFY(begin_rename(QStringLiteral("Shelf B")));
    editor = visible_name_field();
    QVERIFY(editor);
    QTRY_VERIFY(editor->property("activeFocus").toBool());
    editor->setProperty("text", QStringLiteral("Cancelled"));
    QTest::keyClick(window_.get(), Qt::Key_Escape);
    QTRY_VERIFY(!visible_name_field());
    QVERIFY(shelf_names().contains(QStringLiteral("Shelf B")));
    QVERIFY(!shelf_names().contains(QStringLiteral("Cancelled")));

    QVERIFY(begin_rename(QStringLiteral("Shelf B")));
    editor = visible_name_field();
    QVERIFY(editor);
    QTRY_VERIFY(editor->property("activeFocus").toBool());
    editor->setProperty("text", QStringLiteral("Shelf C"));
    column->forceActiveFocus();
    QTRY_VERIFY(shelf_names().contains(QStringLiteral("Shelf C")));
    QVERIFY(!shelf_names().contains(QStringLiteral("Shelf B")));
    QVERIFY(!visible_name_field());

    QVERIFY(begin_rename(QStringLiteral("Shelf C")));
    editor = visible_name_field();
    QVERIFY(editor);
    QTRY_VERIFY(editor->property("activeFocus").toBool());
    editor->setProperty("text", QString());
    QTest::keyClick(window_.get(), Qt::Key_Return);
    QTRY_VERIFY(!visible_name_field());
    QVERIFY(shelf_names().contains(QStringLiteral("Shelf C")));
    QVERIFY(shelf_names().contains(QStringLiteral("Other")));
    QVERIFY(column->property("shelfDraggingEnabled").toBool());

    QVERIFY(begin_rename(QStringLiteral("Shelf C")));
    editor = visible_name_field();
    QVERIFY(editor);
    QTRY_VERIFY(editor->property("activeFocus").toBool());
    editor->setProperty("text", QStringLiteral("Other"));
    QTest::keyClick(window_.get(), Qt::Key_Return);
    QTRY_VERIFY(!visible_name_field());
    QVERIFY(shelf_names().contains(QStringLiteral("Shelf C")));
    QVERIFY(shelf_names().contains(QStringLiteral("Other")));
    QVERIFY(column->property("shelfDraggingEnabled").toBool());
}

// The topmost shown item with this text.
QQuickItem* LibraryViewsTest::with_text(const QString& text) const {
    QQuickItem* found = nullptr;
    for (QQuickItem* item : niratan::test::visual_items(window_->contentItem())) {
        if (item->isVisible() && item->property("text").toString() == text) {
            found = item;
        }
    }
    return found;
}

void LibraryViewsTest::click(QQuickItem* item, Qt::MouseButton button) {
    QVERIFY(niratan::test::wait_until_clickable(item));
    QTest::mouseClick(window_.get(), button, Qt::NoModifier,
                      item->mapToScene(item->boundingRect().center()).toPoint());
}

// Rename, Mark Read and Delete from a card's menu, far down the shelf.
void LibraryViewsTest::a_changed_book_leaves_the_shelf_where_it_was() {
    const BookStorage storage(niratan::storage::data_root());
    for (int number = 10; number < 60; ++number) {
        const std::string name = "Book " + std::to_string(number);
        QVERIFY(add_book(storage, name, name, ""));
    }
    QVERIFY(show_page(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")),
                      1100, 720));
    auto* grid = named(QStringLiteral("libraryBookGrid"));
    QVERIFY(grid);
    const qreal scrolled = 3 * grid->property("cellHeight").toReal();
    grid->setProperty("contentY", scrolled);
    const auto choose = [&](const QString& title, const QString& action) {
        QQuickItem* card = nullptr;
        QTRY_VERIFY((card = with_text(title)));
        click(card, Qt::RightButton);
        QTRY_VERIFY(with_text(action));
        click(with_text(action));
    };
    const auto shown_title = [&] {
        const QRectF view(grid->mapToScene({}), grid->size());
        for (QQuickItem* card : named_items(QStringLiteral("libraryBookCard"))) {
            if (view.contains(card->mapRectToScene(card->boundingRect()))) {
                return card->property("title").toString();
            }
        }
        return QString();
    };

    QString title;
    QTRY_VERIFY(!(title = shown_title()).isEmpty());
    choose(title, QStringLiteral("Rename"));
    QTRY_VERIFY(with_text(QStringLiteral("Save")));
    for (const char letter : {'B', 'o', 'o', 'k', 'x'}) {
        QTest::keyClick(window_.get(), letter);
    }
    QTest::keyClick(window_.get(), Qt::Key_Return);
    QTRY_VERIFY(!grid_titles().contains(title));
    QCOMPARE(grid->property("contentY").toReal(), scrolled);

    QTRY_VERIFY(!(title = shown_title()).isEmpty());
    choose(title, QStringLiteral("Mark Read"));
    QTRY_VERIFY(with_text(QStringLiteral("Your place in the book moves to the end.")));
    click(with_text(QStringLiteral("Mark Read")));
    QTest::qWait(50);
    QCOMPARE(grid->property("contentY").toReal(), scrolled);

    choose(title, QStringLiteral("Delete"));
    QTRY_VERIFY(with_text(QStringLiteral("Your place and highlights in this book are deleted too. "
                                         "Your reading statistics are kept.")));
    click(with_text(QStringLiteral("Delete")));
    QTRY_VERIFY(!grid_titles().contains(title));
    QCOMPARE(grid->property("contentY").toReal(), scrolled);

    // Another view of the shelf starts at its top.
    auto* model = page_->findChild<LibraryViewModel*>();
    model->setSortOption(1);
    QVERIFY(grid->property("contentY").toReal() < 0);
}

// Move and Delete would otherwise act on books that are not on the page.
void LibraryViewsTest::another_shelf_starts_without_a_selection() {
    QVERIFY(show_page(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")),
                      1100, 720));
    click(named(QStringLiteral("selectBooksButton")));
    click(named(QStringLiteral("libraryBookCard")));
    QTRY_COMPARE(page_->property("selectedCount").toInt(), 1);
    click(shelf_row(QStringLiteral("Other")));
    QTRY_COMPARE(grid_titles().size(), 1);
    QCOMPARE(page_->property("selectedCount").toInt(), 0);
    QVERIFY(page_->property("selecting").toBool());
}

void LibraryViewsTest::a_taken_shelf_name_keeps_the_dialog_open() {
    QVERIFY(show_page(QUrl(QStringLiteral("qrc:/qt/qml/Niratan/src/views/pages/LibraryPage.qml")),
                      1100, 720));
    const QStringList before = shelf_names();
    click(with_text(QStringLiteral("New Shelf")));
    QTRY_VERIFY(with_text(QStringLiteral("Create")));
    const auto type = [&](const QString& name) {
        for (const QChar letter : name) {
            QTest::keyClick(window_.get(), letter.toLatin1());
        }
        QTest::keyClick(window_.get(), Qt::Key_Return);
    };
    type(QStringLiteral("other"));
    QTRY_VERIFY(with_text(QStringLiteral("A shelf with this name exists.")));
    QVERIFY(with_text(QStringLiteral("Create")));
    QCOMPARE(shelf_names(), before);

    type(QStringLiteral("2"));
    QTRY_COMPARE(shelf_names(), before + QStringList{QStringLiteral("other2")});
    QTRY_VERIFY(!with_text(QStringLiteral("Create")));
}

int main(int argc, char* argv[]) {
    QtWebEngineQuick::initialize();
    QGuiApplication app(argc, argv);
    niratan::test::configure_qml_test_app();
    QGuiApplication::setQuitOnLastWindowClosed(false);
    LibraryViewsTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_library_views.moc"
