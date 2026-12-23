// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "reader_view_model.h"

#include <QDateTime>

#include <functional>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "models/profiles/reader_settings.h"
#include "services/audio/local_audio.h"
#include "services/audio/local_audio_database.h"
#include "services/audio/local_file_server.h"
#include "services/books/book_storage.h"
#include "services/reader/book_session.h"
#include "services/reader/reading_tracker.h"
#include "services/storage/app_roots.h"

namespace niratan::viewmodels {

inline std::int64_t now_milliseconds() {
    return QDateTime::currentMSecsSinceEpoch();
}

struct ReaderViewModel::State {
    class BookMediaServer {
       public:
        using ImageLookup =
            std::function<std::optional<audio::LocalFileServer::BookImage>(std::string_view)>;

        explicit BookMediaServer(std::string database, quint16 port);

        // An empty lookup marks the end of a book and clears both media routes.
        void set_book_images(std::string route, ImageLookup lookup);
        quint16 port() const;
        quint16 primary_port() const;
        void set_local_audio_enabled(bool enabled);
        bool local_audio_enabled() const;
        quint16 serve_cover(std::optional<QByteArray> bytes);
        // Installs the popup cue's clip on the primary server and returns its
        // listening port, or 0 when the server cannot bind.
        quint16 serve_sasayaki_audio(const QByteArray& data);

       private:
        audio::LocalFileServer primary_;
        std::optional<audio::LocalFileServer> gallery_fallback_;
        bool local_audio_enabled_ = false;
    };

    State(std::function<void()> on_settings_changed, quint16 media_port)
        : storage(storage::data_root()),
          settings_watch(storage.app_directory(), std::move(on_settings_changed)),
          assets(reader::load_reader_scripts()),
          gallery_server(audio::local_audio_database_path(), media_port) {}

    books::BookStorage storage;
    reader::ReaderSettingsWatch settings_watch;
    reader::ReaderScripts assets;
    profiles::ReaderProfileSettings settings = profiles::default_reader_settings();
    std::optional<profiles::ReaderProfileSettings> loaded_settings;
    std::string content_language = "ja";
    int scan_length = 16;
    bool scan_non_japanese = true;
    int lookup_offset = -1;
    std::optional<reader::BookSession> session;
    std::string epub_path;
    std::size_t search_revision = 0;
    QVariantList search_results;
    int search_state = 0;
    QVariantList gallery_images;
    std::set<std::string, std::less<>> gallery_paths;
    bool gallery_loading = false;
    std::size_t gallery_revision = 0;
    BookMediaServer gallery_server;
    std::vector<books::Highlight> highlights;
    // With their places in `highlights`, in the order they were deleted.
    std::vector<std::pair<std::size_t, books::Highlight>> removed_highlights;
    books::BookMetadata book;
    bool has_book = false;
    std::optional<int> opening;
    int open_requests = 0;

    // The store must outlive the tracker that borrows it.
    std::unique_ptr<reader::BookStatisticsStore> statistics_store;
    std::unique_ptr<reader::ReadingTracker> tracker;
    bool statistics_enabled = false;
    bool reader_active = false;
    bool jump_pending = false;
    int statistics_today_characters = 0;
    int statistics_today_seconds = 0;
    int statistics_session_speed = 0;
    int statistics_session_minutes = 0;
    // In seconds.
    double statistics_session_seconds = 0.0;
    bool tracking = false;
    int chapter_index = 0;
    double chapter_progress = 0.0;
    // The exact chapter and progress to return to, newest last.
    std::vector<std::pair<int, double>> back_history;
    std::vector<std::pair<int, double>> forward_history;
    int page_width = 800;
    int page_height = 600;
    int page_count = 0;
    int page_index = 0;
    std::vector<int> spine_page_counts;
    // Per spine, the spine-local character offset where each measured page starts.
    std::vector<std::vector<int>> spine_page_starts;
    int spine_page_offset = 0;
    int revision = 0;
    bool restoring = false;
    bool report_restored_page = false;
    bool reveal_cue_after_restore = false;
    QString fragment;
    QString error;
    QString chapter_url;
    bool bookmark_edited = false;
    bool dark = false;
    bool system_dark = false;
    std::string background;
    std::string text;
    std::string info_color;
};

}  // namespace niratan::viewmodels
