#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -e
cd "$(dirname "$0")/.."
fail=0

check() {
    if rg -n -e "$2" "$3"; then
        echo "layer violation [$1]: $3"
        fail=1
    else
        status=$?
        [ "$status" -eq 1 ] || exit "$status"
    fi
}

check services-gui '#include <Q(Quick|Gui|Widgets)' src/services
check viewmodel-io \
    '#include <Q(File|Dir|FileSystemWatcher|Process)>|json_file\.h|read_json_file|write_json_file|std::filesystem' \
    src/viewmodels
check view-io \
    '#include <Q(File|Dir|FileSystemWatcher|Process|TemporaryFile|SaveFile)>|json_file\.h|read_json_file|write_json_file|std::filesystem' \
    src/views
exit "$fail"
