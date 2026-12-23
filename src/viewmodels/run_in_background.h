// SPDX-License-Identifier: GPL-3.0-or-later
//
// Runs `work` on the global thread pool and hands its result to `finished` on
// the owner's thread. Without the owner, `finished` does not run; the work is
// still completed. The application waits for running work when it quits.

#pragma once

#include <QFutureWatcher>
#include <QObject>
#include <QPromise>
#include <QThreadPool>

#include <type_traits>
#include <utility>

namespace niratan::viewmodels {

template <typename Work, typename Finished>
void run_in_background(QObject* owner, Work work, Finished finished) {
    using Result = std::invoke_result_t<Work>;
    auto* watcher = new QFutureWatcher<Result>(owner);
    QObject::connect(watcher, &QFutureWatcher<Result>::finished, owner,
                     [watcher, finished = std::move(finished)]() mutable {
                         watcher->deleteLater();
                         finished(watcher->result());
                     });
    QPromise<Result> promise;
    watcher->setFuture(promise.future());
    QThreadPool::globalInstance()->start(
        [promise = std::move(promise), work = std::move(work)]() mutable {
            promise.start();
            promise.addResult(work());
            promise.finish();
        });
}

}  // namespace niratan::viewmodels
