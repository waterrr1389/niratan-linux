// SPDX-License-Identifier: GPL-3.0-or-later

#include "reader_view_model_state.h"

#include <QFutureWatcher>
#include <QPromise>
#include <QThreadPool>

#include <optional>
#include <utility>
#include <vector>

#include "services/reader/book_search.h"

namespace niratan::viewmodels {

QVariantList ReaderViewModel::search_results() const {
    return state_->search_results;
}

int ReaderViewModel::search_state() const {
    return state_->search_state;
}

bool ReaderViewModel::hasSearchableText(const QString& query) const {
    return reader::has_searchable_text(query);
}

void ReaderViewModel::clearBookSearch() {
    ++state_->search_revision;
    state_->search_results.clear();
    state_->search_state = 0;
    emit searchChanged();
}

void ReaderViewModel::searchBook(const QString& query) {
    if (!state_->session || !hasSearchableText(query)) {
        clearBookSearch();
        return;
    }
    using Results = std::optional<std::vector<reader::SearchHit>>;
    const auto revision = ++state_->search_revision;
    const auto path = state_->epub_path;
    state_->search_results.clear();
    state_->search_state = 1;
    emit searchChanged();
    auto* watcher = new QFutureWatcher<Results>(this);
    connect(watcher, &QFutureWatcher<Results>::finished, this, [this, watcher, revision] {
        watcher->deleteLater();
        if (revision != state_->search_revision) {
            return;
        }
        const auto hits = watcher->result();
        state_->search_state = hits ? 2 : 3;
        if (hits) {
            const std::vector<int> group_counts = reader::search_group_counts(*hits);
            for (std::size_t i = 0; i < hits->size(); ++i) {
                const auto& hit = hits->at(i);
                state_->search_results.append(QVariantMap{
                    {QStringLiteral("groupCount"), group_counts[i]},
                    {QStringLiteral("character"), hit.character},
                    {QStringLiteral("label"), hit.label},
                    {QStringLiteral("before"), hit.snippet.left(hit.match_start).toHtmlEscaped()},
                    {QStringLiteral("match"),
                     hit.snippet.mid(hit.match_start, hit.match_end - hit.match_start)
                         .toHtmlEscaped()},
                    {QStringLiteral("after"), hit.snippet.mid(hit.match_end).toHtmlEscaped()},
                });
            }
        }
        emit searchChanged();
    });
    QPromise<Results> promise;
    watcher->setFuture(promise.future());
    QThreadPool::globalInstance()->start([work = std::move(promise), path, query]() mutable {
        work.start();
        work.addResult(reader::search_epub(path, query));
        work.finish();
    });
}

}  // namespace niratan::viewmodels
