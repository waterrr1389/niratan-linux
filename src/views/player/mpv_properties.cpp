// SPDX-License-Identifier: GPL-3.0-or-later
// Typed access to the mpv handle's properties and commands for MpvItem,
// following HSMpvClient.mm's property helpers. Every call is a no-op or
// returns its fallback while the handle is missing.

#include "mpv_item.h"

#include <cstdint>

void MpvItem::command(const QByteArray& name) {
    if (handle_ == nullptr) {
        return;
    }
    mpv_command_string(handle_, name.constData());
}

void MpvItem::set_property(const char* name, const QString& value) {
    if (handle_ == nullptr) {
        return;
    }
    const QByteArray utf8 = value.toUtf8();
    mpv_set_property_string(handle_, name, utf8.constData());
}

void MpvItem::set_property(const char* name, double value) {
    if (handle_ == nullptr) {
        return;
    }
    mpv_set_property(handle_, name, MPV_FORMAT_DOUBLE, &value);
}

void MpvItem::set_property(const char* name, int value) {
    if (handle_ == nullptr) {
        return;
    }
    std::int64_t wide = value;
    mpv_set_property(handle_, name, MPV_FORMAT_INT64, &wide);
}

void MpvItem::set_property(const char* name, bool value) {
    if (handle_ == nullptr) {
        return;
    }
    int flag = value ? 1 : 0;
    mpv_set_property(handle_, name, MPV_FORMAT_FLAG, &flag);
}

double MpvItem::get_double(const char* name, double fallback) const {
    if (handle_ == nullptr) {
        return fallback;
    }
    double value = 0.0;
    if (mpv_get_property(handle_, name, MPV_FORMAT_DOUBLE, &value) < 0) {
        return fallback;
    }
    return value;
}

bool MpvItem::get_bool(const char* name, bool fallback) const {
    if (handle_ == nullptr) {
        return fallback;
    }
    int value = 0;
    if (mpv_get_property(handle_, name, MPV_FORMAT_FLAG, &value) < 0) {
        return fallback;
    }
    return value != 0;
}

QString MpvItem::get_string(const char* name) const {
    if (handle_ == nullptr) {
        return {};
    }
    char* value = mpv_get_property_string(handle_, name);
    if (value == nullptr) {
        return {};
    }
    const QString text = QString::fromUtf8(value);
    mpv_free(value);
    return text;
}

QString MpvItem::mpvProperty(const QString& name) const {
    return get_string(name.toUtf8().constData());
}
