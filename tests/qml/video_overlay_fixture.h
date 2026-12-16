// SPDX-License-Identifier: GPL-3.0-or-later
//
// Shared setup for the Video window overlay tests: a finder for an item by
// its QML type name, and a one-entry dictionary (星, star) imported into the
// test's data root so a subtitle lookup has a result.

#pragma once

#include "services/dictionary/dictionary_store.h"
#include "services/storage/app_paths.h"

#include "../dictionary/yomitan_fixture.h"

#include <QByteArray>
#include <QLatin1StringView>
#include <QQuickItem>
#include <QString>

#include <filesystem>

namespace niratan::test {

inline QQuickItem* find_type(QQuickItem* item, QLatin1StringView type) {
    if (QLatin1StringView(item->metaObject()->className()).startsWith(type)) {
        return item;
    }
    for (QQuickItem* child : item->childItems()) {
        if (QQuickItem* found = find_type(child, type)) {
            return found;
        }
    }
    return nullptr;
}

inline bool import_dictionary(const QString& folder) {
    const auto zip = std::filesystem::path(folder.toStdString()) / "dictionary.zip";
    niratan::test::write_stored_zip(
        zip,
        {{QStringLiteral("index.json"), niratan::test::minimal_index(QStringLiteral("Probe"))},
         {QStringLiteral("term_bank_1.json"),
          QByteArray(R"([["星","ほし","","n",0,["star"],1,""]])")}});
    return niratan::dictionary::DictionaryStore(niratan::storage::dictionaries_root())
        .import_zip(zip)
        .ok;
}

}  // namespace niratan::test
