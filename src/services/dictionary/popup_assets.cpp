// SPDX-License-Identifier: GPL-3.0-or-later

#include "popup_assets.h"

#include <QFile>
#include <QString>

#include <array>
#include <string>

namespace {

std::string read_resource(const char* path) {
    QFile file(QString::fromLatin1(path));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll().toStdString();
}

// The popup script parts in the order the document runs them: later parts
// call functions and read constants the earlier ones declare.
constexpr std::array popup_script_parts{
    ":/niratan/dictionary_popup/popup_base.js",
    ":/niratan/dictionary_popup/popup_furigana.js",
    ":/niratan/dictionary_popup/popup_glossary.js",
    ":/niratan/dictionary_popup/popup_mining.js",
    ":/niratan/dictionary_popup/popup_structured_content.js",
    ":/niratan/dictionary_popup/popup_tags.js",
    ":/niratan/dictionary_popup/popup_actions.js",
    ":/niratan/dictionary_popup/popup_entry.js",
    ":/niratan/dictionary_popup/popup_history.js",
    ":/niratan/dictionary_popup/popup_layout.js",
    ":/niratan/dictionary_popup/popup_render.js",
};

std::string read_popup_script() {
    std::string script;
    for (const char* part : popup_script_parts) {
        script += read_resource(part);
        script += '\n';
    }
    return script;
}
}  // namespace

namespace niratan::dictionary {

PopupAssets load_popup_assets() {
    return {read_resource(":/niratan/dictionary_popup/popup.css"), read_popup_script(),
            read_resource(":/niratan/dictionary_popup/selection.js"),
            read_resource(":/qtwebchannel/qwebchannel.js"),
            read_resource(":/niratan/dictionary_popup/bridge.js")};
}

}  // namespace niratan::dictionary
