cmake_minimum_required(VERSION 3.28)

project(niratan VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Tests link the whole application layer, and LLD links it several times
# faster than GNU ld.
find_program(LLD_PROGRAM ld.lld)
if(LLD_PROGRAM)
    add_link_options(-fuse-ld=lld)
endif()

# Worktrees and branch switches rebuild the same sources; ccache shares the
# objects between build directories when it is installed.
find_program(CCACHE_PROGRAM ccache)
if(CCACHE_PROGRAM)
    set(CMAKE_C_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
    set(CMAKE_CXX_COMPILER_LAUNCHER ${CCACHE_PROGRAM})
endif()

# The dictionary library is consumed as-is. Its own warnings must not fail
# this build, and its sources are never patched from here.
set(HOSHI_WARNINGS ${CMAKE_CXX_FLAGS})
# Debug builds the project libraries as shared objects, so the many test
# executables do not each carry a copy of them; Release stays static so the
# installed binary depends only on system libraries.
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    set(CMAKE_POSITION_INDEPENDENT_CODE ON)
    set(niratan_library_type SHARED)
    set(niratan_qml_options NO_PLUGIN)
else()
    set(niratan_library_type STATIC)
endif()
add_subdirectory(third_party/hoshidicts EXCLUDE_FROM_ALL)
set(CMAKE_CXX_FLAGS ${HOSHI_WARNINGS})

# The colour science behind the tinted interface. Upstream has no CMake build;
# only the parts models/color/interface_palette.cpp needs are compiled, as is.
set(mcu_directory ${CMAKE_SOURCE_DIR}/third_party/material-color-utilities)
add_library(material_color_utilities STATIC
    ${mcu_directory}/cpp/cam/cam.cc
    ${mcu_directory}/cpp/cam/hct.cc
    ${mcu_directory}/cpp/cam/hct_solver.cc
    ${mcu_directory}/cpp/cam/viewing_conditions.cc
    ${mcu_directory}/cpp/palettes/tones.cc
    ${mcu_directory}/cpp/quantize/celebi.cc
    ${mcu_directory}/cpp/quantize/lab.cc
    ${mcu_directory}/cpp/quantize/wsmeans.cc
    ${mcu_directory}/cpp/quantize/wu.cc
    ${mcu_directory}/cpp/score/score.cc
    ${mcu_directory}/cpp/utils/utils.cc
)
target_compile_features(material_color_utilities PUBLIC cxx_std_23)
target_include_directories(material_color_utilities SYSTEM
    PUBLIC ${mcu_directory}
    PRIVATE ${CMAKE_SOURCE_DIR}/third_party/absl-shim)

# The release build is the installed app; the gate builds and runs the
# tests in the debug build.
option(NIRATAN_BUILD_TESTS "Build the test executables" ON)

# Most compile time is spent parsing Qt and standard headers, and Qt 6.12
# instantiates std::format in nearly every file. Those stable headers are
# precompiled once; project headers stay out because they change often.
# Each file still includes what it uses, so the build also works with
# CMAKE_DISABLE_PRECOMPILE_HEADERS. ccache keeps hitting through the
# per-project sloppiness passed on its command line.
if(NOT CMAKE_DISABLE_PRECOMPILE_HEADERS)
    set(niratan_core_pch <QVariant> <QDateTime> <QLocale> <QDebug> <QJsonObject>
        <format> <optional> <string> <vector>)
    set(niratan_ui_pch ${niratan_core_pch} <QJSValue> <QtQml/qqmlregistration.h>)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:SHELL:-Xclang -fno-pch-timestamp>")
        if(CCACHE_PROGRAM)
            list(APPEND CMAKE_CXX_COMPILER_LAUNCHER
                "sloppiness=pch_defines,time_macros,include_file_mtime,include_file_ctime")
        endif()
    endif()
endif()

find_package(Qt6 6.12 REQUIRED COMPONENTS Quick QuickControls2 Test Network DBus WebEngineQuick
    WebChannelQuick QuickDialogs2 OpenGL Multimedia)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
qt_standard_project_setup(REQUIRES 6.12)
# Each QML module gets its own directory under one import path, so the control
# style can name the Niratan module it draws from.
set(QT_QML_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml)
find_package(SQLite3 REQUIRED)
find_package(libzip REQUIRED)

qt_add_library(niratan_core ${niratan_library_type}
    src/models/dictionary/audio_source.cpp
    src/models/dictionary/dictionary_config.cpp
    src/models/dictionary/dictionary_index.cpp
    src/models/dictionary/dictionary_recommendation.cpp
    src/services/anki/field_mapping.cpp
    src/services/anki/fetch_metadata.cpp
    src/services/anki/mapping_options.cpp
    src/services/anki/duplicate_scope.cpp
    src/services/anki/duplicate_query.cpp
    src/services/anki/duplicate_lookup.cpp
    src/services/anki/glossary_markup.cpp
    src/services/anki/media_naming.cpp
    src/services/anki/field_content.cpp
    src/services/anki/anki_connect.cpp
    src/services/anki/anki_config.cpp
    src/services/anki/anki_config_codec.cpp
    src/services/anki/anki_requests.cpp
    src/services/anki/mining_gate.cpp
    src/services/anki/mining.cpp
    src/services/anki/mining_card.cpp
    src/services/anki/note_queue.cpp
    src/services/anki/card_count.cpp
    src/services/anki/popup_options.cpp
    src/services/audio/audio_request.cpp
    src/services/audio/local_audio.cpp
    src/services/audio/local_audio_database.cpp
    src/services/audio/local_file_server.cpp
    src/services/audio/recording_preference.cpp
    src/services/audio/web_audio_download.cpp
    src/services/audiobook/audiobook_metadata.cpp
    src/services/dictionary/dictionary_store.cpp
    src/services/dictionary/dictionary_download.cpp
    src/services/dictionary/dictionary_config_store.cpp
    src/services/dictionary/lookup_configuration.cpp
    src/services/dictionary/dictionary_media.cpp
    src/services/dictionary/media_type.cpp
    src/services/dictionary/dictionary_query.cpp
    src/services/dictionary/dictionary_rename.cpp
    src/services/dictionary/frequency_rank.cpp
    src/services/dictionary/popup_entries.cpp
    src/services/dictionary/popup_html.cpp
    src/services/dictionary/popup_assets.cpp
    src/services/dictionary/search_history.cpp
    src/services/dictionary/text_selection.cpp
    src/services/dictionary/term_dictionaries.cpp
    src/services/reader/theme.cpp
    src/services/reader/book_session.cpp
    src/services/reader/css_sanitizer.cpp
    src/services/reader/chapter_remaining.cpp
    src/services/reader/toc_target.cpp
    src/services/reader/book_search.cpp
    src/services/reader/character_normalizer.cpp
    src/services/reader/document_context.cpp
    src/services/reader/layout.cpp
    src/services/reader/reader_css.cpp
    src/services/reader/reader_shell.cpp
    src/services/reader/reading_tracker.cpp
    src/models/statistics/dashboard_charts.cpp
    src/models/statistics/dashboard_models.cpp
    src/models/statistics/dashboard_models_internal.h
    src/models/statistics/reader_statistics.cpp
    src/models/books/book.cpp
    src/models/books/library_model.cpp
    src/models/books/library_shelf_order.cpp
    src/services/books/book_storage.cpp
    src/services/books/library_watch.cpp
    src/services/books/library_watch.h
    src/services/desktop/running_copy.cpp
    src/services/desktop/running_copy.h
    src/services/desktop/wallpaper.cpp
    src/services/desktop/wallpaper.h
    src/services/fonts/font_store.cpp
    src/services/fonts/font_store.h
    src/models/books/book.h
    src/models/color/color_hex.cpp
    src/models/color/interface_palette.cpp
    src/models/js_number.cpp
    src/models/json_fields.cpp
    src/models/profiles/content_language.cpp
    src/models/profiles/dictionary_settings.cpp
    src/models/profiles/profile_index.cpp
    src/models/profiles/profile_index_json.cpp
    src/models/profiles/profile_ops.cpp
    src/models/profiles/reader_settings.cpp
    src/models/sasayaki/sasayaki.cpp
    src/models/sasayaki/sasayaki_settings.cpp
    src/models/statistics/statistics.cpp
    src/models/video_window_aspect.cpp
    src/services/sync/ttu_naming.cpp
    src/services/sync/drive_error.cpp
    src/services/sync/drive_files.cpp
    src/services/sync/drive_client.cpp
    src/services/sync/oauth_policy.cpp
    src/services/sync/oauth_credentials.cpp
    src/services/sync/oauth_loopback.cpp
    src/services/sync/sync_config.cpp
    src/services/sync/oauth_client.cpp
    src/services/sync/ttu_progress.cpp
    src/services/sync/ttu_baseline.cpp
    src/services/sync/ttu_drive.cpp
    src/services/sync/ttu_sync.cpp
    src/services/sync/ttu_sync_sidecars.cpp
    src/services/sync/ttu_convert.cpp
    src/services/sync/ttu_convert_xhtml.cpp
    src/services/sasayaki/srt_parser.cpp
    src/services/sasayaki/cue_timeline.cpp
    src/services/sasayaki/cue_audio.cpp
    src/services/sasayaki/matcher.cpp
    src/services/sasayaki/match_chapters.cpp
    src/services/statistics/statistics_storage.cpp
    src/services/statistics/statistics_storage_codec.cpp
    src/services/novels/epub_book.cpp
    src/services/novels/epub_book_path.cpp
    src/services/novels/epub_book_toc.cpp
    src/services/player/audio_clip.cpp
    src/services/player/mining_history.cpp
    src/services/player/mining_history_store.cpp
    src/services/player/playback_controls.cpp
    src/services/player/playback_history.cpp
    src/services/player/resume_options.cpp
    src/services/player/screenshot_capture.cpp
    src/services/player/secondary_subtitle_layout.cpp
    src/services/player/subtitle_default.cpp
    src/services/player/subtitle_document.cpp
    src/services/player/subtitle_gap_playback.cpp
    src/services/player/subtitle_ass.cpp
    src/services/player/transcript_extractor.cpp
    src/services/player/transcript_extractor.h
    src/services/player/mpvacious_source.cpp
    src/services/player/video_mining.cpp
    src/services/player/video_mining_store.cpp
    src/services/player/video_settings.cpp
    src/services/player/video_study_search.cpp
    src/services/jimaku/jimaku_client.cpp
    src/services/jimaku/jimaku_client.h
    src/services/jimaku/jimaku_models.cpp
    src/services/jimaku/jimaku_site.cpp
    src/services/jimaku/jimaku_store.cpp
    src/services/subdl/subdl_client.cpp
    src/services/subdl/subdl_client.h
    src/services/subdl/subdl_models.cpp
    src/services/subdl/subdl_site.cpp
    src/services/subdl/subdl_store.cpp
    src/services/jiten/book_title.cpp
    src/services/jiten/jiten_account.cpp
    src/services/jiten/jiten_account.h
    src/services/jiten/jiten_client.cpp
    src/services/jiten/jiten_client.h
    src/services/jiten/jiten_models.cpp
    src/services/jiten/jiten_store.cpp
    src/services/jiten/media_title.cpp
    src/services/profiles/profile_repository.cpp
    src/services/remote/key_account.cpp
    src/services/remote/key_account.h
    src/services/remote/key_file.cpp
    src/services/remote/site_client.cpp
    src/services/remote/site_client.h
    src/services/remote/site_store.cpp
    src/services/settings/dictionary_settings_watch.cpp
    src/services/settings/dictionary_settings_watch.h
    src/services/settings/global_settings.cpp
    src/services/settings/settings_store.cpp
    src/services/storage/app_paths.cpp
    src/services/storage/json_file.cpp
    src/services/subtitles/download_run.cpp
    src/services/subtitles/download_run.h
    src/services/subtitles/english_names.cpp
    src/services/subtitles/existing_subtitle.cpp
    src/services/subtitles/season_plan.cpp
    src/services/subtitles/sidecar_name.cpp
    src/services/subtitles/subtitle_archive.cpp
    src/services/subtitles/subtitle_install.cpp
    src/services/subtitles/subtitle_match.cpp
    src/services/subtitles/subtitle_site.h
    src/services/subtitles/text_encoding.cpp
    src/services/video/library_catalog.cpp
    src/services/video/library_catalog.h
    src/services/video/library_catalog_codec.cpp
    src/services/video/library_catalog_internal.h
    src/services/video/library_metadata.cpp
    src/services/video/library_scan.cpp
    src/services/video/media_types.cpp
    src/services/video/media_types.h
    src/services/video/thumbnail_generator.cpp
    src/services/video/thumbnail_scheduler.cpp
    src/services/video/thumbnail_scheduler.h
    src/services/video/thumbnail_store.cpp
    src/services/video/thumbnail_store.h
    src/services/video/video_playlist.cpp
    src/services/video/video_playlist.h
)
qt_add_resources(niratan_core "dictionary_popup_assets"
    PREFIX "/niratan/dictionary_popup"
    BASE "src/web/dictionary_popup"
    FILES
        src/web/dictionary_popup/popup.css
        src/web/dictionary_popup/popup_base.js
        src/web/dictionary_popup/popup_furigana.js
        src/web/dictionary_popup/popup_glossary.js
        src/web/dictionary_popup/popup_mining.js
        src/web/dictionary_popup/popup_structured_content.js
        src/web/dictionary_popup/popup_tags.js
        src/web/dictionary_popup/popup_actions.js
        src/web/dictionary_popup/popup_entry.js
        src/web/dictionary_popup/popup_history.js
        src/web/dictionary_popup/popup_layout.js
        src/web/dictionary_popup/popup_render.js
        src/web/dictionary_popup/bridge.js
)
# The reader's selection.js also serves the popup document
# (PopupWebView.constructHtml loads the same script), compiled under the popup
# prefix so services/dictionary can read it without the reader's resources.
qt_add_resources(niratan_core "dictionary_popup_selection"
    PREFIX "/niratan/dictionary_popup"
    BASE "src/web/reader"
    FILES
        src/web/reader/selection.js
)
target_include_directories(niratan_core PUBLIC src)
target_link_libraries(niratan_core PUBLIC hoshidicts Qt6::Core Qt6::Network SQLite3::SQLite3 libzip::zip)
target_link_libraries(niratan_core PRIVATE glaze::glaze material_color_utilities Qt6::DBus)
target_compile_options(niratan_core PRIVATE -Wall -Wextra -Wpedantic -Werror)

# The application layer above niratan_core: view models, view C++ types and
# the Niratan QML module, as a library so tests can link it.
qt_add_library(niratan_app ${niratan_library_type}
    src/viewmodels/anki/mining_view_model.cpp
    src/viewmodels/anki/mining_view_model.h
    src/viewmodels/anki/mining_view_model_capture.cpp
    src/viewmodels/anki/mining_view_model_internal.h
    src/viewmodels/anki/mining_view_model_sasayaki.cpp
    src/viewmodels/anki/video_mining_capture.cpp
    src/viewmodels/anki/anki_settings_view_model.cpp
    src/viewmodels/anki/anki_settings_view_model.h
    src/viewmodels/anki/anki_queue_backend.cpp
    src/viewmodels/anki/anki_queue_backend.h
    src/viewmodels/dictionary/dictionary_popup_model.cpp
    src/viewmodels/dictionary/dictionary_popup_model.h
    src/viewmodels/dictionary/dictionary_settings_view_model.cpp
    src/viewmodels/dictionary/dictionary_settings_view_model.h
    src/viewmodels/dictionary/dictionary_settings_view_model_catalog.cpp
    src/viewmodels/dictionary/dictionary_settings_view_model_operations.cpp
    src/viewmodels/dictionary/dictionary_settings_view_model_catalog.h
    src/viewmodels/subtitles/jimaku_account_view_model.cpp
    src/viewmodels/subtitles/jimaku_account_view_model.h
    src/viewmodels/subtitles/subdl_account_view_model.cpp
    src/viewmodels/subtitles/subdl_account_view_model.h
    src/viewmodels/subtitles/subtitle_search_view_model.cpp
    src/viewmodels/subtitles/subtitle_search_view_model.h
    src/viewmodels/subtitles/subtitle_season_view_model.cpp
    src/viewmodels/subtitles/subtitle_season_view_model.h
    src/viewmodels/subtitles/season_rows_model.cpp
    src/viewmodels/subtitles/season_rows_model.h
    src/viewmodels/subtitles/subtitle_title_view_model.cpp
    src/viewmodels/subtitles/subtitle_title_view_model.h
    src/viewmodels/subtitles/subtitle_texts.cpp
    src/viewmodels/jiten/jiten_account_view_model.cpp
    src/viewmodels/jiten/jiten_account_view_model.h
    src/viewmodels/jiten/jiten_words_view_model.cpp
    src/viewmodels/jiten/jiten_words_view_model.h
    src/viewmodels/home/home_view_model.cpp
    src/viewmodels/home/home_view_model.h
    src/viewmodels/run_in_background.h
    src/viewmodels/library/book_import.cpp
    src/viewmodels/library/book_import.h
    src/viewmodels/library/library_book_entry.cpp
    src/viewmodels/library/library_book_entry.h
    src/viewmodels/library/library_view_model.cpp
    src/viewmodels/library/library_view_model_reorder.cpp
    src/viewmodels/library/library_view_model_search.cpp
    src/viewmodels/library/library_view_model_shelves.cpp
    src/viewmodels/library/library_view_model.h
    src/viewmodels/profiles/profiles_view_model.cpp
    src/viewmodels/profiles/profiles_view_model.h
    src/viewmodels/sasayaki/sasayaki_player_policy.cpp
    src/viewmodels/sasayaki/sasayaki_player_policy.h
    src/viewmodels/sasayaki/sasayaki_settings_view_model.cpp
    src/viewmodels/sasayaki/sasayaki_settings_view_model.h
    src/viewmodels/sasayaki/sasayaki_view_model.cpp
    src/viewmodels/sasayaki/sasayaki_view_model_match.cpp
    src/viewmodels/sasayaki/sasayaki_view_model_mining.cpp
    src/viewmodels/sasayaki/sasayaki_view_model_playback.cpp
    src/viewmodels/sasayaki/sasayaki_view_model_popup.cpp
    src/viewmodels/sasayaki/sasayaki_view_model_audiobook.cpp
    src/viewmodels/sasayaki/sasayaki_view_model.h
    src/viewmodels/statistics/statistics_format.cpp
    src/viewmodels/statistics/statistics_format.h
    src/viewmodels/statistics/statistics_view_model.cpp
    src/viewmodels/statistics/statistics_view_model_projection.cpp
    src/viewmodels/statistics/statistics_view_model_state.h
    src/viewmodels/statistics/statistics_view_model.h
    src/viewmodels/video/video_library_view_model.cpp
    src/viewmodels/video/video_library_view_model.h
    src/viewmodels/video/video_library_thumbnails.cpp
    src/viewmodels/video/video_library_commands.cpp
    src/viewmodels/video/video_library_rows.cpp
    src/viewmodels/video/video_library_rows.h
    src/viewmodels/video/video_library_sections.cpp
    src/viewmodels/player/player_inspector_view_model.cpp
    src/viewmodels/player/player_inspector_view_model.h
    src/viewmodels/player/player_key_commands.cpp
    src/viewmodels/player/player_key_commands.h
    src/viewmodels/player/player_lookup_policy.cpp
    src/viewmodels/player/player_lookup_policy.h
    src/viewmodels/player/player_lookup_view_model.cpp
    src/viewmodels/player/player_lookup_view_model.h
    src/viewmodels/player/player_speed.cpp
    src/viewmodels/player/player_speed.h
    src/viewmodels/player/player_study_view_model.cpp
    src/viewmodels/player/player_study_view_model.h
    src/viewmodels/player/player_study_view_model_navigation.cpp
    src/viewmodels/player/player_study_view_model_state.h
    src/viewmodels/settings/key_account_view_model.cpp
    src/viewmodels/settings/key_account_view_model.h
    src/viewmodels/settings/audio_database_import.cpp
    src/viewmodels/settings/audio_database_import.h
    src/viewmodels/settings/interface_animation_speed.cpp
    src/viewmodels/settings/interface_animation_speed.h
    src/viewmodels/settings/interface_colors.cpp
    src/viewmodels/settings/interface_colors.h
    src/viewmodels/settings/interface_glass.cpp
    src/viewmodels/settings/interface_glass.h
    src/viewmodels/settings/settings_interface_colors.cpp
    src/viewmodels/settings/settings_dictionary_preferences.cpp
    src/viewmodels/settings/settings_popup_settings.cpp
    src/viewmodels/settings/settings_reader_colors.cpp
    src/viewmodels/settings/settings_reader_display.cpp
    src/viewmodels/settings/settings_storage.cpp
    src/viewmodels/settings/settings_view_model.cpp
    src/viewmodels/settings/word_audio_settings_view_model.cpp
    src/viewmodels/settings/word_audio_settings_view_model.h
    src/viewmodels/settings/settings_view_model.h
    src/viewmodels/settings/settings_view_model_state.h
    src/viewmodels/settings/video_settings_view_model.cpp
    src/viewmodels/settings/video_settings_view_model.h
    src/viewmodels/sync/sync_settings_view_model.cpp
    src/viewmodels/sync/sync_settings_view_model_books.cpp
    src/viewmodels/sync/sync_settings_view_model_state.h
    src/viewmodels/sync/sync_settings_view_model.h
    src/viewmodels/reader/reader_view_model.cpp
    src/viewmodels/reader/reader_view_model_gallery.cpp
    src/viewmodels/reader/reader_view_model_highlights.cpp
    src/viewmodels/reader/reader_view_model.h
    src/viewmodels/reader/reader_view_model_mining.cpp
    src/viewmodels/reader/reader_view_model_navigation.cpp
    src/viewmodels/reader/reader_view_model_pagination.cpp
    src/viewmodels/reader/reader_view_model_presentation.cpp
    src/viewmodels/reader/reader_view_model_search.cpp
    src/viewmodels/reader/reader_presentation.cpp
    src/viewmodels/reader/reader_presentation.h
    src/viewmodels/reader/reader_view_model_state.h
    src/viewmodels/reader/reader_view_model_statistics.cpp
    src/viewmodels/reader/reader_view_model_appearance.cpp
    src/viewmodels/reader/reader_view_model_fonts.cpp
    src/viewmodels/reader/reader_view_model_sync.cpp
    src/views/player/mpv_item.cpp
    src/views/player/mpv_item.h
    src/views/player/mpv_video_output.cpp
    src/views/player/video_window_aspect_bridge.cpp
    src/views/player/video_window_aspect_bridge.h
    src/views/player/mpv_gap_playback.cpp
    src/views/player/mpv_playback_history.cpp
    src/views/player/mpv_properties.cpp
    src/views/player/mpv_subtitles.cpp
    src/views/player/mpv_tracks.cpp
    src/views/player/mpv_video_settings.cpp
    src/views/player/mpv_secondary_appearance.cpp
    src/views/player/mpv_renderer.cpp
    src/views/player/mpv_renderer.h
    src/views/components/liquid_glass.cpp
    src/views/components/liquid_glass.h
    src/views/components/ground.cpp
    src/views/components/ground.h
    src/views/reader/reader_scheme_handler.cpp
    src/views/reader/reader_scheme_handler.h
    src/views/dictionary/audio_scheme_handler.cpp
    src/views/dictionary/audio_scheme_handler.h
    src/views/dictionary/dictionary_media_scheme_handler.cpp
    src/views/dictionary/dictionary_media_scheme_handler.h
    src/views/dictionary/popup_documents.cpp
    src/views/dictionary/popup_documents.h
    src/views/shell/main_window_memory.cpp
    src/views/shell/main_window_memory.h
    src/views/shell/raise_window.cpp
    src/views/shell/raise_window.h
    src/views/shell/web_profile_setup.cpp
    src/views/shell/web_profile_setup.h
    src/views/shell/window_chrome.cpp
    src/views/shell/window_chrome.h
    src/views/components/continuous_rectangle.cpp
    src/views/components/continuous_rectangle.h
    src/views/components/keyboard_focus.cpp
    src/views/components/keyboard_focus.h
    src/views/shell/window_frame.cpp
    src/views/shell/window_frame.h
    src/views/theme/theme_palette.cpp
    src/views/theme/theme_palette.h
    src/views/theme/theme_state.cpp
    src/views/theme/theme_state.h
    src/views/motion/spring_motion.cpp
    src/views/motion/spring_motion.h
    src/views/motion/spring_solver.cpp
    src/views/motion/spring_solver.h
    src/views/motion/wheel_glide.cpp
    src/views/motion/wheel_glide.h
)
qt_add_resources(niratan_app "reader_scripts"
    PREFIX "/niratan/reader"
    BASE "src/web/reader"
    FILES
        src/web/reader/highlights.js
        src/web/reader/paragraph.js
        src/web/reader/reader.js
        src/web/reader/reader_common.js
        src/web/reader/scrollreader.js
        src/web/reader/selection.js
        src/web/reader/shift_hover.js
)
set_source_files_properties(src/views/theme/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(src/views/components/FontFamilies.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
set_source_files_properties(src/views/components/FormSections.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(niratan_app
    ${niratan_qml_options}
    URI Niratan
    QML_FILES
        src/views/MainWindow.qml
        src/views/components/ColorWell.qml
        src/views/components/CoverSizeSlider.qml
        src/views/components/FormButton.qml
        src/views/components/FormButtonRow.qml
        src/views/components/FormColorRow.qml
        src/views/components/FormDivider.qml
        src/views/components/FormLinkRow.qml
        src/views/components/FormPickerRow.qml
        src/views/components/FormRow.qml
        src/views/components/ListMenuPopup.qml
        src/views/components/FontFamilies.qml
        src/views/components/FormSection.qml
        src/views/components/FormSections.qml
        src/views/components/InspectorFormSection.qml
        src/views/components/InspectorFormRow.qml
        src/views/components/FormSegmentedRow.qml
        src/views/components/FormError.qml
        src/views/components/FormSliderRow.qml
        src/views/components/FormStepperRow.qml
        src/views/components/FormToggleRow.qml
        src/views/components/AudioSourceMenu.qml
        src/views/components/ChipButton.qml
        src/views/components/BookAccessRecorder.qml
        src/views/components/CardLift.qml
        src/views/components/CheckBadge.qml
        src/views/components/ChromeButton.qml
        src/views/components/ClickGuard.qml
        src/views/components/CoverSizePopup.qml
        src/views/components/CrossfadeIcon.qml
        src/views/components/DialogCard.qml
        src/views/components/FormChoiceRow.qml
        src/views/components/GlyphButton.qml
        src/views/components/WindowButton.qml
        src/views/components/WindowButtons.qml
        src/views/components/IconTabBar.qml
        src/views/components/InlineField.qml
        src/views/components/StepperDisplay.qml
        src/views/components/TrackSlider.qml
        src/views/components/GlassBackdrop.qml
        src/views/components/GlassCapsule.qml
        src/views/components/GlassMenu.qml
        src/views/components/GlassPlate.qml
        src/views/components/FloatingButton.qml
        src/views/components/GlassSurface.qml
        src/views/components/GridEntrance.qml
        src/views/components/GridEntranceCue.qml
        src/views/components/HoverFade.qml
        src/views/components/Icon.qml
        src/views/components/IconButton.qml
        src/views/components/ImportStatus.qml
        src/views/components/InputShield.qml
        src/views/components/LibraryErrorAlert.qml
        src/views/components/VideoErrorAlert.qml
        src/views/components/LinkButton.qml
        src/views/components/SidePanel.qml
        src/views/components/MenuPicker.qml
        src/views/components/PickerCheckmark.qml
        src/views/components/PageHeader.qml
        src/views/components/PageNotice.qml
        src/views/components/PanelHeader.qml
        src/views/components/PanelScaffold.qml
        src/views/components/ReorderArea.qml
        src/views/components/RevealTranslate.qml
        src/views/components/SearchBar.qml
        src/views/components/SecondClickShield.qml
        src/views/components/RoundedBody.qml
        src/views/components/RoundedImage.qml
        src/views/components/SegmentedPicker.qml
        src/views/components/SlidingSelection.qml
        src/views/components/PopIn.qml
        src/views/components/ProgressMotion.qml
        src/views/components/SourceListCaption.qml
        src/views/components/SourceListColumn.qml
        src/views/components/SourceListRow.qml
        src/views/components/SourceListSelection.qml
        src/views/components/SourceListTitle.qml
        src/views/components/InspectorList.qml
        src/views/components/InspectorListRow.qml
        src/views/components/ListSectionHeader.qml
        src/views/components/FadingScaffold.qml
        src/views/components/SubtitleSitePicker.qml
        src/views/components/SubtitleTitleStates.qml
        src/views/components/ListStatus.qml
        src/views/components/ModalSheet.qml
        src/views/components/SheetMessage.qml
        src/views/components/TitleChooser.qml
        src/views/components/LoadingOverlay.qml
        src/views/components/MediaCue.qml
        src/views/components/MediaThumbnail.qml
        src/views/components/StepperControl.qml
        src/views/components/StateTint.qml
        src/views/components/PressMotion.qml
        src/views/components/StyledLabel.qml
        src/views/components/SwitchTrack.qml
        src/views/components/ToggleSwitch.qml
        src/views/components/ToolbarButton.qml
        src/views/components/ToolbarGroup.qml
        src/views/components/ToolbarUnderlay.qml
        src/views/components/AlertDialog.qml
        src/views/components/SyncConflictDialog.qml
        src/views/components/HeroCard.qml
        src/views/components/MetricLabel.qml
        src/views/components/ProgressTrack.qml
        src/views/components/SectionTitle.qml
        src/views/components/UnavailableView.qml
        src/views/components/UnderlineTabBar.qml
        src/views/components/ValueRow.qml
        src/views/dictionary/AnkiMiningToast.qml
        src/views/dictionary/AudioErrorLabel.qml
        src/views/dictionary/HostedLookupCard.qml
        src/views/dictionary/DictionaryWebView.qml
        src/views/dictionary/SearchHistoryList.qml
        src/views/icons/icon_map.js
        src/views/video/video_library_modes.js
        src/views/video/video_open.js
        src/views/components/stored_color.js
        src/views/icons/phosphor/regular/cloud.svg
        src/views/icons/phosphor/regular/arrows-clockwise.svg
        src/views/icons/phosphor/regular/arrow-down.svg
        src/views/icons/phosphor/regular/arrow-up.svg
        src/views/icons/phosphor/fill/skip-back-fill.svg
        src/views/icons/phosphor/fill/skip-forward-fill.svg
        src/views/icons/phosphor/fill/speaker-slash-fill.svg
        src/views/icons/phosphor/fill/speaker-low-fill.svg
        src/views/icons/phosphor/fill/speaker-high-fill.svg
        src/views/icons/phosphor/fill/eye-slash-fill.svg
        src/views/icons/phosphor/fill/fast-forward-fill.svg
        src/views/icons/phosphor/fill/pause-fill.svg
        src/views/icons/phosphor/fill/play-fill.svg
        src/views/icons/phosphor/fill/rewind-fill.svg
        src/views/icons/phosphor/fill/x-circle-fill.svg
        src/views/icons/phosphor/fill/chart-bar-fill.svg
        src/views/icons/phosphor/fill/clock-counter-clockwise-fill.svg
        src/views/icons/phosphor/fill/film-script-fill.svg
        src/views/icons/phosphor/fill/gear-fill.svg
        src/views/icons/phosphor/fill/headphones-fill.svg
        src/views/icons/phosphor/fill/highlighter-fill.svg
        src/views/icons/phosphor/fill/images-fill.svg
        src/views/icons/phosphor/fill/palette-fill.svg
        src/views/icons/phosphor/fill/sidebar-simple-fill.svg
        src/views/icons/phosphor/fill/squares-four-fill.svg
        src/views/icons/phosphor/fill/subtitles-fill.svg
        src/views/icons/phosphor/fill/timer-fill.svg
        src/views/icons/phosphor/fill/tray-arrow-down-fill.svg
        src/views/icons/phosphor/bold/list-bullets-bold.svg
        src/views/icons/phosphor/bold/list-numbers-bold.svg
        src/views/icons/phosphor/bold/translate-bold.svg
        src/views/icons/phosphor/bold/waveform-bold.svg
        src/views/icons/phosphor/bold/magnifying-glass-bold.svg
        src/views/icons/phosphor/fill/book-fill.svg
        src/views/icons/phosphor/fill/book-open-text-fill.svg
        src/views/icons/phosphor/fill/books-fill.svg
        src/views/icons/phosphor/fill/clock-fill.svg
        src/views/icons/phosphor/fill/cloud-fill.svg
        src/views/icons/phosphor/fill/film-strip-fill.svg
        src/views/icons/phosphor/fill/folder-fill.svg
        src/views/icons/phosphor/fill/house-fill.svg
        src/views/icons/phosphor/fill/play-circle-fill.svg
        src/views/icons/phosphor/fill/stack-fill.svg
        src/views/icons/phosphor/fill/stack-simple-fill.svg
        src/views/icons/phosphor/fill/tray-fill.svg
        src/views/icons/phosphor/fill/user-circle-check-fill.svg
        src/views/icons/phosphor/fill/warning-fill.svg
        src/views/icons/phosphor/bold/chart-line-bold.svg
        src/views/icons/phosphor/bold/circle-dashed-bold.svg
        src/views/icons/phosphor/bold/list-checks-bold.svg
        src/views/icons/phosphor/regular/fast-forward.svg
        src/views/icons/phosphor/regular/arrows-in.svg
        src/views/icons/phosphor/regular/arrows-out.svg
        src/views/icons/phosphor/regular/arrow-clockwise.svg
        src/views/icons/phosphor/regular/arrow-line-right.svg
        src/views/icons/phosphor/regular/book.svg
        src/views/icons/phosphor/regular/bookmark-simple.svg
        src/views/icons/phosphor/regular/book-open-text.svg
        src/views/icons/phosphor/regular/books.svg
        src/views/icons/phosphor/regular/house.svg
        src/views/icons/phosphor/regular/calendar-blank.svg
        src/views/icons/phosphor/regular/chart-line.svg
        src/views/icons/phosphor/regular/brackets-curly.svg
        src/views/icons/phosphor/regular/chat-exclamation.svg
        src/views/icons/phosphor/regular/circle.svg
        src/views/icons/phosphor/regular/circle-dashed.svg
        src/views/icons/phosphor/regular/check-circle.svg
        src/views/icons/phosphor/regular/dots-three.svg
        src/views/icons/phosphor/regular/film-script.svg
        src/views/icons/phosphor/regular/film-strip.svg
        src/views/icons/phosphor/regular/folder-plus.svg
        src/views/icons/phosphor/regular/info.svg
        src/views/icons/phosphor/regular/play-circle.svg
        src/views/icons/phosphor/regular/skip-back.svg
        src/views/icons/phosphor/regular/squares-four.svg
        src/views/icons/phosphor/regular/stack.svg
        src/views/icons/phosphor/regular/stack-simple.svg
        src/views/icons/phosphor/regular/star.svg
        src/views/icons/phosphor/regular/text-t.svg
        src/views/icons/phosphor/regular/warning.svg
        src/views/icons/phosphor/regular/x-circle.svg
        src/views/icons/phosphor/fill/star-fill.svg
        src/views/icons/phosphor/regular/gear.svg
        src/views/icons/phosphor/regular/list-checks.svg
        src/views/icons/phosphor/regular/magnifying-glass.svg
        src/views/icons/phosphor/regular/plus.svg
        src/views/icons/phosphor/regular/caret-up-down.svg
        src/views/icons/phosphor/regular/arrows-down-up.svg
        src/views/icons/phosphor/regular/arrows-out-simple.svg
        src/views/icons/phosphor/regular/image.svg
        src/views/icons/phosphor/regular/clock.svg
        src/views/icons/phosphor/regular/camera.svg
        src/views/icons/phosphor/regular/text-aa.svg
        src/views/icons/phosphor/regular/list.svg
        src/views/icons/phosphor/regular/folder.svg
        src/views/icons/phosphor/regular/tray.svg
        src/views/icons/phosphor/regular/translate.svg
        src/views/icons/phosphor/regular/user-circle-check.svg
        src/views/icons/phosphor/regular/pencil-simple.svg
        src/views/icons/phosphor/regular/cursor-text.svg
        src/views/icons/phosphor/fill/check-circle-fill.svg
        src/views/icons/phosphor/regular/caret-down.svg
        src/views/icons/phosphor/regular/caret-up.svg
        src/views/icons/phosphor/bold/arrow-up-right-bold.svg
        src/views/icons/phosphor/bold/check-bold.svg
        src/views/icons/phosphor/regular/sidebar-simple.svg
        src/views/icons/phosphor/regular/caret-left.svg
        src/views/icons/phosphor/regular/caret-right.svg
        src/views/icons/phosphor/regular/chart-bar.svg
        src/views/icons/phosphor/regular/clock-clockwise.svg
        src/views/icons/phosphor/regular/clock-counter-clockwise.svg
        src/views/icons/phosphor/regular/headphones.svg
        src/views/icons/phosphor/regular/highlighter.svg
        src/views/icons/phosphor/regular/images.svg
        src/views/icons/phosphor/regular/list-bullets.svg
        src/views/icons/phosphor/regular/palette.svg
        src/views/icons/phosphor/regular/timer.svg
        src/views/icons/phosphor/regular/trash.svg
        src/views/icons/phosphor/regular/tray-arrow-down.svg
        src/views/icons/phosphor/regular/export.svg
        src/views/icons/phosphor/regular/waveform.svg
        src/views/icons/phosphor/regular/x.svg
        src/views/icons/phosphor/light/minus-light.svg
        src/views/icons/phosphor/light/square-light.svg
        src/views/icons/phosphor/light/copy-simple-light.svg
        src/views/icons/phosphor/light/x-light.svg
        src/views/icons/phosphor/regular/video.svg
        src/views/shell/ChromeWindow.qml
        src/views/shell/NoAnswerWindow.qml
        src/views/shell/TitleBarArea.qml
        src/views/shell/WindowDragArea.qml
        src/views/shell/ReaderWindow.qml
        src/views/shell/VideoWindow.qml
        src/views/shell/SectionStack.qml
        src/views/shell/Sidebar.qml
        src/views/pages/AnkiQueuePage.qml
        src/views/pages/AnkiSettingsPage.qml
        src/views/pages/DictionaryPage.qml
        src/views/pages/DictionarySettingsPage.qml
        src/views/pages/LibraryBookCard.qml
        src/views/pages/LibraryDialogs.qml
        src/views/pages/HomePage.qml
        src/views/home/HomeCaption.qml
        src/views/home/HomeCard.qml
        src/views/home/HomeContinueReadingCard.qml
        src/views/home/HomeContinueWatchingCard.qml
        src/views/home/HomeCover.qml
        src/views/home/HomePressable.qml
        src/views/home/HomeRecentlyAddedCard.qml
        src/views/home/HomeTodayCard.qml
        src/views/home/HomeWeekCard.qml
        src/views/pages/LibraryPage.qml
        src/views/pages/LibraryShelfSidebar.qml
        src/views/pages/PlayerPage.qml
        src/views/pages/ProfilesPage.qml
        src/views/pages/SasayakiSettingsForm.qml
        src/views/pages/StatisticsPage.qml
        src/views/pages/VideoLibraryPage.qml
        src/views/video/VideoLibraryContent.qml
        src/views/video/SeasonSubtitlesContent.qml
        src/views/video/SeasonSubtitlesPanel.qml
        src/views/video/VideoLibraryDialogs.qml
        src/views/jiten/JitenWordsPanel.qml
        src/views/video/VideoLibraryItem.qml
        src/views/video/VideoLibraryListRow.qml
        src/views/video/VideoLibraryPosterCard.qml
        src/views/video/VideoPlayerWatch.qml
        src/views/video/VideoLibrarySectionHeader.qml
        src/views/video/VideoLibrarySidebar.qml
        src/views/video/VideoLibraryToolbar.qml
        src/views/statistics/StatisticsCalendarCard.qml
        src/views/statistics/StatisticsCard.qml
        src/views/statistics/StatisticsBookDetailsDialog.qml
        src/views/statistics/StatisticsDeleteDialog.qml
        src/views/statistics/StatisticsGoalCard.qml
        src/views/statistics/StatisticsMetricTile.qml
        src/views/statistics/StatisticsRankingCard.qml
        src/views/statistics/StatisticsSectionHeader.qml
        src/views/statistics/StatisticsSegments.qml
        src/views/statistics/StatisticsSelectedRangeCard.qml
        src/views/statistics/StatisticsShelfCard.qml
        src/views/statistics/StatisticsSpeedCard.qml
        src/views/statistics/StatisticsTodayCard.qml
        src/views/statistics/StatisticsTrendCard.qml
        src/views/statistics/StatisticsWeekCard.qml
        src/views/pages/SettingsPage.qml
        src/views/pages/SettingsSectionRail.qml
        src/views/settings/AppearanceSettings.qml
        src/views/settings/ReaderDisplayCard.qml
        src/views/settings/StatisticsSettings.qml
        src/views/settings/WordAudioSettings.qml
        src/views/settings/DictionaryLibraryList.qml
        src/views/settings/DictionarySelectionDialog.qml
        src/views/settings/SyncSettings.qml
        src/views/settings/ApiKeySection.qml
        src/views/settings/GlassSettingsSection.qml
        src/views/settings/JimakuSettings.qml
        src/views/settings/SubdlSettings.qml
        src/views/settings/JitenSettings.qml
        src/views/settings/VideoSettings.qml
        src/views/reader/SasayakiChaptersTab.qml
        src/views/reader/ReaderAppearancePanel.qml
        src/views/reader/ReaderBottomControls.qml
        src/views/reader/reader_link.js
        src/views/reader/ReaderGoToChaptersTab.qml
        src/views/reader/ReaderGoToList.qml
        src/views/reader/ReaderGoToHighlightsTab.qml
        src/views/reader/ReaderGoToPanel.qml
        src/views/reader/ReaderGoToSearchTab.qml
        src/views/reader/ReaderSidePanel.qml
        src/views/reader/ReaderTopInfo.qml
        src/views/reader/SasayakiPanel.qml
        src/views/reader/SasayakiPlaybackHeader.qml
        src/views/reader/SasayakiResourcesTab.qml
        src/views/reader/SasayakiSettingsTab.qml
        src/views/reader/SasayakiShortcuts.qml
        src/views/reader/ReaderStatisticsInspector.qml
        src/views/reader/ReaderGallery.qml
        src/views/reader/LookupCard.qml
        src/views/reader/LookupActionBar.qml
        src/views/reader/LookupControl.qml
        src/views/reader/LookupSteps.qml
        src/views/reader/ReaderLookupSurface.qml
        src/views/player/PlayerEmptyState.qml
        src/views/player/PlayerDropHandler.qml
        src/views/player/PlayerScreenshot.qml
        src/views/player/PlayerLoadingOverlay.qml
        src/views/player/PlayerLookupFocus.qml
        src/views/player/PlayerOsd.qml
        src/views/player/PlayerStageInput.qml
        src/views/player/PlayerChrome.qml
        src/views/player/PlayerCommands.qml
        src/views/player/PlayerControlBar.qml
        src/views/player/PlayerKeyDispatch.qml
        src/views/player/PlayerStudySidebar.qml
        src/views/player/VideoErrorDialog.qml
        src/views/player/StudySidebar.qml
        src/views/player/StudyLoopMarker.qml
        src/views/player/TranscriptAlignToolbar.qml
        src/views/player/StudyTimelineRow.qml
        src/views/player/VideoOpenMenu.qml
        src/views/player/PlayerEmptyState.qml
        src/views/player/VideoControlBar.qml
        src/views/player/VideoProgressStrip.qml
        src/views/player/VideoTransportControls.qml
        src/views/player/VideoInspectorPanel.qml
        src/views/player/VideoInspectorSection.qml
        src/views/player/VideoInspectorEpisodesTab.qml
        src/views/player/VideoFullScreen.qml
        src/views/player/VideoInspectorVideoTab.qml
        src/views/player/VideoInspectorAudioTab.qml
        src/views/player/VideoInspectorSubtitlesTab.qml
        src/views/player/VideoInspectorOffsetEditor.qml
        src/views/player/VideoInspectorSubtitleTiming.qml
        src/views/player/VideoInspectorSubtitleAppearance.qml
        src/views/player/VideoInspectorSpeedSection.qml
        src/views/player/VideoInspectorTrackSection.qml
        src/views/player/SubtitleSearchContent.qml
        src/views/player/SubtitleSearchPanel.qml
        src/views/player/VideoSpeedPanel.qml
        src/views/player/VideoVolumeControl.qml
        src/views/player/VideoLookupLayer.qml
        src/views/player/VideoLookupSurface.qml
        src/views/player/VideoSubtitleOverlay.qml
        src/views/player/VideoSubtitleText.qml
        src/views/icons/phosphor/fill/video-fill.svg
        src/views/icons/phosphor/regular/list-numbers.svg
        src/views/icons/phosphor/regular/subtitles.svg
        src/views/icons/phosphor/regular/picture-in-picture.svg
        src/views/icons/phosphor/regular/repeat.svg
        src/views/icons/phosphor/regular/arrows-left-right.svg
        src/views/icons/phosphor/regular/cpu.svg
        src/views/icons/phosphor/regular/sun-horizon.svg
        src/views/icons/phosphor/regular/sun.svg
        src/views/icons/phosphor/regular/circle-half.svg
        src/views/icons/phosphor/regular/drop.svg
        src/views/icons/phosphor/regular/faders.svg
        src/views/icons/phosphor/regular/keyboard.svg
        src/views/icons/phosphor/regular/text-b.svg
        src/views/icons/phosphor/regular/textbox.svg
        src/views/icons/phosphor/regular/rectangle-dashed.svg
        src/views/icons/phosphor/regular/rectangle.svg
        src/views/icons/phosphor/regular/text-align-left.svg
        src/views/icons/phosphor/regular/minus.svg
        src/views/icons/phosphor/regular/caret-double-left.svg
        src/views/icons/phosphor/regular/caret-double-right.svg
        src/views/icons/phosphor/regular/arrow-counter-clockwise.svg
        src/views/icons/phosphor/regular/align-top-simple.svg
        src/views/icons/phosphor/regular/align-bottom-simple.svg
        src/views/pages/ReaderPage.qml
        src/views/theme/ControlKitSheet.qml
        src/views/theme/LookupToastSheet.qml
        src/views/theme/DemoSubtitleTitle.qml
        src/views/theme/SeasonSubtitlesSheet.qml
        src/views/theme/SubtitleSearchSheet.qml
        src/views/theme/GlassSampleScene.qml
        src/views/theme/SurfaceFills.qml
        src/views/theme/PlayerChromeSheet.qml
        src/views/theme/Theme.qml
        src/views/theme/ThemeMetrics.qml
        src/views/theme/ThemeMotion.qml
        src/views/theme/ThemeControlMetrics.qml
        src/views/theme/ThemePreview.qml
)
# The interface font, Inter, stands in for SF Pro; Japanese falls back to the
# system's Noto Sans CJK JP.
qt_add_resources(niratan_app "interface_font"
    PREFIX "/niratan/fonts"
    BASE third_party/fonts/inter
    FILES third_party/fonts/inter/InterVariable.ttf
)
# The glass of GlassPlate. BATCHABLE leaves the plain variant in
# place beside the one the scene graph's batching picks.
find_package(Qt6 REQUIRED COMPONENTS ShaderTools)
qt_add_shaders(niratan_app "glass_shaders"
    BATCHABLE
    GLSL "100 es,120,150"
    PREFIX "/niratan/shaders"
    BASE src/views/components/shaders
    FILES
        src/views/components/shaders/glass_pass.vert
        src/views/components/shaders/glass_reduce.frag
        src/views/components/shaders/glass_blur.frag
        src/views/components/shaders/liquid_glass.vert
        src/views/components/shaders/liquid_glass.frag
)
target_link_libraries(niratan_app PUBLIC niratan_core Qt6::Quick Qt6::QuickControls2
    Qt6::WebEngineQuick Qt6::WebChannelQuick Qt6::QuickDialogs2 Qt6::OpenGL
    Qt6::Multimedia PkgConfig::MPV)
# The wheel glide moves Flickable content through Qt's private Flickable API
# (src/views/motion/wheel_glide.cpp), and an item's focus reason is private
# (src/views/components/keyboard_focus.cpp).
find_package(Qt6 REQUIRED COMPONENTS QuickPrivate)
target_link_libraries(niratan_app PRIVATE Qt6::QuickPrivate)
# The frameless windows' shadow is KWin's (src/views/shell/window_frame.cpp):
# KDE Plasma is the supported desktop, so KWindowSystem is required. The
# Wayland tiled state comes from QtWaylandClient's private window.
find_package(KF6WindowSystem REQUIRED)
target_link_libraries(niratan_app PRIVATE KF6::WindowSystem)
find_package(Qt6 REQUIRED COMPONENTS WaylandClientPrivate)
target_link_libraries(niratan_app PRIVATE Qt6::WaylandClientPrivate)
target_include_directories(niratan_app PUBLIC src/views/theme src/viewmodels/dictionary
    src/viewmodels/anki src/viewmodels/reader src/views/reader src/viewmodels/library src/views/player
    src/views/dictionary src/views/shell src/views/motion src/views/components
    src/viewmodels/profiles src/viewmodels/sasayaki src/viewmodels/statistics
    src/viewmodels/player src/viewmodels/settings src/viewmodels/sync src/viewmodels/video
    src/viewmodels/home src/viewmodels/jiten src/viewmodels/subtitles)
target_compile_options(niratan_app PRIVATE -Wall -Wextra -Wpedantic -Werror)

# The Niratan control style: every Qt Quick control drawn after its macOS
# counterpart from Theme tokens. Controls it does not define come from Basic.
qt_add_library(niratan_style ${niratan_library_type})
qt_add_qml_module(niratan_style
    ${niratan_qml_options}
    URI NiratanStyle
    VERSION 1.0
    IMPORTS QtQuick.Controls.Basic
    DEPENDENCIES Niratan
    QML_FILES
        src/views/style/ApplicationWindow.qml
        src/views/style/BusyIndicator.qml
        src/views/style/Button.qml
        src/views/style/CheckBox.qml
        src/views/style/ComboBox.qml
        src/views/style/Dialog.qml
        src/views/style/DialogButtonBox.qml
        src/views/style/FieldBackground.qml
        src/views/style/FloatingBackground.qml
        src/views/style/ItemDelegate.qml
        src/views/style/Label.qml
        src/views/style/Menu.qml
        src/views/style/MenuItem.qml
        src/views/style/MenuSeparator.qml
        src/views/style/MenuMotion.qml
        src/views/style/ModalDim.qml
        src/views/style/Page.qml
        src/views/style/Pane.qml
        src/views/style/Popup.qml
        src/views/style/PopupEnter.qml
        src/views/style/ProgressBar.qml
        src/views/style/RadioButton.qml
        src/views/style/ScrollBar.qml
        src/views/style/ScrollIndicator.qml
        src/views/style/ScrollView.qml
        src/views/style/Slider.qml
        src/views/style/SpinBox.qml
        src/views/style/Switch.qml
        src/views/style/TabBar.qml
        src/views/style/TabButton.qml
        src/views/style/TextArea.qml
        src/views/style/TextField.qml
        src/views/style/ToolButton.qml
        src/views/style/ToolTip.qml
)
target_link_libraries(niratan_style PRIVATE Qt6::Quick Qt6::QuickControls2
    Qt6::QuickTemplates2)

# Both shared modules register their embedded QML when loaded, even when
# a QML-only consumer has no C++ symbol references to retain them.
add_library(niratan_qml INTERFACE)
if(niratan_library_type STREQUAL "SHARED")
    target_link_libraries(niratan_qml INTERFACE "-Wl,--push-state,--no-as-needed"
        niratan_app niratan_style "-Wl,--pop-state")
else()
    target_link_libraries(niratan_qml INTERFACE niratan_app niratan_appplugin
        niratan_style niratan_styleplugin)
endif()
qt_add_executable(niratan src/main.cpp)
target_link_libraries(niratan PRIVATE niratan_qml)
target_compile_definitions(niratan PRIVATE NIRATAN_VERSION="${PROJECT_VERSION}")
target_link_options(niratan PRIVATE $<$<CONFIG:Release>:-s>)
target_compile_options(niratan PRIVATE -Wall -Wextra -Wpedantic -Werror)

# The KDE desktop entry launches the release binary, and KDE keeps serving the
# previous build from its service cache until that cache is rebuilt.
find_program(NIRATAN_KBUILDSYCOCA kbuildsycoca6)
if(NIRATAN_KBUILDSYCOCA AND CMAKE_BUILD_TYPE STREQUAL "Release")
    add_custom_command(TARGET niratan POST_BUILD
        COMMAND sh -c "'${NIRATAN_KBUILDSYCOCA}' > /dev/null 2>&1 || true"
        COMMENT "Refreshing the KDE service cache"
        VERBATIM)
endif()

if(niratan_core_pch)
    target_precompile_headers(niratan_core PRIVATE ${niratan_core_pch})
    foreach(target niratan_app niratan_style)
        target_precompile_headers(${target} PRIVATE ${niratan_ui_pch})
    endforeach()
endif()
if(NIRATAN_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
