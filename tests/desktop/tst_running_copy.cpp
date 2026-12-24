// SPDX-License-Identifier: GPL-3.0-or-later
//
// Real processes on private data folders: this executable started with
// --copy <folder> is a copy of the application that prints how its start went
// and then each activation token it is shown with.

#include "services/desktop/running_copy.h"

#include <QCoreApplication>
#include <QProcess>
#include <QTemporaryDir>
#include <QTest>

#include <csignal>
#include <cstdio>
#include <filesystem>
#include <memory>

using niratan::desktop::RunningCopy;
using namespace std::chrono_literals;

namespace {

std::filesystem::path path_of(const QString& path) {
    return path.toStdString();
}

int run_copy(int argc, char* argv[]) {
    const QCoreApplication app(argc, argv);
    RunningCopy copy(argv[2]);
    QObject::connect(&copy, &RunningCopy::shown_again, [](const QByteArray& token) {
        std::printf("shown %s\n", token.constData());
        std::fflush(stdout);
    });
    if (copy.start("token") != RunningCopy::Start::first) {
        return 1;
    }
    std::puts("first");
    std::fflush(stdout);
    return QCoreApplication::exec();
}

}  // namespace

class RunningCopyTest : public QObject {
    Q_OBJECT

   private slots:
    void init() {
        folder_ = std::make_unique<QTemporaryDir>();
        copy_ = std::make_unique<QProcess>();
        copy_->start(QCoreApplication::applicationFilePath(),
                     {QStringLiteral("--copy"), folder_->path()});
        QTRY_VERIFY(copy_->canReadLine());
        QCOMPARE(copy_->readLine(), QByteArray("first\n"));
    }

    void cleanup() {
        ::kill(static_cast<pid_t>(copy_->processId()), SIGCONT);
        copy_->kill();
        copy_->waitForFinished();
    }

    // The folder counts, not the path that leads to it.
    void a_second_start_shows_the_running_copy() {
        const QTemporaryDir links;
        const auto link = path_of(links.filePath(QStringLiteral("data")));
        std::filesystem::create_directory_symlink(path_of(folder_->path()), link);
        QCOMPARE(RunningCopy(link).start("from the launcher"), RunningCopy::Start::handed_over);
        QTRY_VERIFY(copy_->canReadLine());
        QCOMPARE(copy_->readLine(), QByteArray("shown from the launcher\n"));
        QCOMPARE(RunningCopy(link).start({}), RunningCopy::Start::handed_over);
        QVERIFY(std::filesystem::is_empty(path_of(folder_->path())));
    }

    void another_folder_is_left_alone() {
        const QTemporaryDir other;
        QCOMPARE(RunningCopy(path_of(other.filePath(QStringLiteral("new/data")))).start({}, 0ms),
                 RunningCopy::Start::first);
    }

    void a_killed_copy_leaves_the_folder_at_once() {
        copy_->kill();
        QVERIFY(copy_->waitForFinished());
        RunningCopy next(path_of(folder_->path()));
        QCOMPARE(next.start({}, 0ms), RunningCopy::Start::first);
    }

    void a_hanging_copy_is_reported() {
        QCOMPARE(::kill(static_cast<pid_t>(copy_->processId()), SIGSTOP), 0);
        QCOMPARE(RunningCopy(path_of(folder_->path())).start({}, 500ms),
                 RunningCopy::Start::no_answer);
    }

    // A copy that is closing answers no more; the next start waits for its end.
    void a_closing_copy_is_waited_for() {
        copy_->kill();
        QVERIFY(copy_->waitForFinished());
        auto closing = std::make_unique<RunningCopy>(path_of(folder_->path()));
        QCOMPARE(closing->start({}), RunningCopy::Start::first);
        closing->stop_answering();
        copy_->start(QCoreApplication::applicationFilePath(),
                     {QStringLiteral("--copy"), folder_->path()});
        QVERIFY(copy_->waitForStarted());
        QTest::qWait(300);
        QVERIFY(!copy_->canReadLine());
        closing.reset();
        QTRY_VERIFY(copy_->canReadLine());
        QCOMPARE(copy_->readLine(), QByteArray("first\n"));
    }

   private:
    std::unique_ptr<QTemporaryDir> folder_;
    std::unique_ptr<QProcess> copy_;
};

int main(int argc, char* argv[]) {
    if (argc == 3 && QByteArray(argv[1]) == "--copy") {
        return run_copy(argc, argv);
    }
    QCoreApplication app(argc, argv);
    RunningCopyTest test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_running_copy.moc"
