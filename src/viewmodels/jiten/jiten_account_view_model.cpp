// SPDX-License-Identifier: GPL-3.0-or-later

#include "jiten_account_view_model.h"

#include <QCoreApplication>

namespace niratan::viewmodels {

using jiten::Failure;

QString jiten_failure_text(Failure failure) {
    const auto text = [](const char* source) {
        return QCoreApplication::translate("Jiten", source);
    };
    switch (failure) {
        case Failure::unauthorized:
            return text("Jiten did not accept the API key. It stops working when a new one is "
                        "generated.");
        case Failure::rate_limited:
            return text("Jiten has had enough requests for now. Try again later.");
        case Failure::unreachable:
            return text("Jiten could not be reached.");
        case Failure::unexpected:
            return text("Jiten sent an answer this version does not understand.");
        case Failure::none:
            break;
    }
    return {};
}

JitenAccountViewModel::JitenAccountViewModel(QObject* parent, const QString& base_url)
    : QObject(parent), store_(jiten::Store::at_app_roots()), client_(base_url, store_),
      connected_(!store_.api_key().isEmpty()) {}

void JitenAccountViewModel::refresh() {
    if (const QString key = store_.api_key(); !key.isEmpty()) {
        check(key, false);
    }
}

void JitenAccountViewModel::connectAccount(const QString& api_key) {
    if (const QString key = api_key.trimmed(); !key.isEmpty()) {
        check(key, true);
    }
}

void JitenAccountViewModel::check(const QString& api_key, bool save) {
    busy_ = true;
    error_.clear();
    emit changed();
    client_.known_words(
        api_key, [this, api_key, save, generation = ++generation_](jiten::Answer<int> answer) {
            if (generation != generation_) {
                return;
            }
            busy_ = false;
            error_ = jiten_failure_text(answer.failure);
            if (answer.failure == Failure::unauthorized) {
                connected_ = false;
                known_words_ = -1;
            }
            if (answer.value) {
                if (save && !store_.save_api_key(api_key)) {
                    error_ = tr("The API key could not be saved.");
                } else {
                    connected_ = true;
                    known_words_ = *answer.value;
                }
            }
            emit changed();
        });
}

void JitenAccountViewModel::disconnectAccount() {
    ++generation_;
    busy_ = false;
    connected_ = !store_.clear_api_key();
    known_words_ = -1;
    error_ = connected_ ? tr("The API key could not be removed.") : QString();
    emit changed();
}

}  // namespace niratan::viewmodels
