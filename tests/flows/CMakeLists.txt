qt_add_executable(tst_flow_statistics
    tst_flow_statistics.cpp
)
target_include_directories(tst_flow_statistics PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_statistics PRIVATE niratan_app Qt6::Test)
target_compile_options(tst_flow_statistics PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_statistics COMMAND tst_flow_statistics)

qt_add_executable(tst_flow_reader_mining
    tst_flow_reader_mining.cpp
    ../support/mining_bridge.h
)
target_include_directories(tst_flow_reader_mining PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_reader_mining PRIVATE niratan_app Qt6::Test
    Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_reader_mining PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_reader_mining COMMAND tst_flow_reader_mining)
set_tests_properties(flow_reader_mining PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

# The flow drives a real application state change through the window system
# interface, a private Qt GUI header.
find_package(Qt6 REQUIRED COMPONENTS GuiPrivate)
qt_add_executable(tst_flow_anki_queue
    tst_flow_anki_queue.cpp
    ../support/mining_bridge.h
)
target_include_directories(tst_flow_anki_queue PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_anki_queue PRIVATE niratan_app Qt6::Test Qt6::GuiPrivate
    Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_anki_queue PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_anki_queue COMMAND tst_flow_anki_queue)
set_tests_properties(flow_anki_queue PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_video_mining
    tst_flow_video_mining.cpp
    ../support/mining_bridge.h
)
target_include_directories(tst_flow_video_mining PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_video_mining PRIVATE niratan_app Qt6::Test
    Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_video_mining PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_video_mining COMMAND tst_flow_video_mining)
set_tests_properties(flow_video_mining PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_sasayaki
    tst_flow_sasayaki.cpp
)
target_include_directories(tst_flow_sasayaki PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_sasayaki PRIVATE niratan_app Qt6::Test
    Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_sasayaki PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_sasayaki COMMAND tst_flow_sasayaki)
set_tests_properties(flow_sasayaki PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_profiles
    tst_flow_profiles.cpp
    ../support/mining_bridge.h
)
target_include_directories(tst_flow_profiles PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_profiles PRIVATE niratan_app Qt6::Test
    Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_profiles PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_profiles COMMAND tst_flow_profiles)
set_tests_properties(flow_profiles PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_lookup_nested
    tst_flow_lookup_nested.cpp
)
target_include_directories(tst_flow_lookup_nested PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_lookup_nested PRIVATE niratan_qml Qt6::Test Qt6::Quick
    Qt6::QuickControls2 Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_lookup_nested PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_lookup_nested COMMAND tst_flow_lookup_nested)
set_tests_properties(flow_lookup_nested PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

# Each slot runs in a fresh process, so its first use meets the web profile
# as the application does at start.
qt_add_executable(tst_flow_startup
    tst_flow_startup.cpp
)
target_include_directories(tst_flow_startup PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
    ${CMAKE_CURRENT_SOURCE_DIR}/../dictionary
)
target_link_libraries(tst_flow_startup PRIVATE niratan_qml Qt6::Test Qt6::Quick
    Qt6::QuickControls2 Qt6::WebEngineQuick Qt6::WebChannelQuick)
target_compile_options(tst_flow_startup PRIVATE -Wall -Wextra -Wpedantic -Werror)
foreach(startup_slot
        a_book_opens_and_looks_up_a_word
        a_first_search_before_the_warm_up_shows_results
        closing_the_shell_closes_its_windows
        a_section_click_returns_to_its_page
        the_reader_shows_the_books_cover
        the_media_port_may_be_taken)
    add_test(NAME flow_startup_${startup_slot} COMMAND tst_flow_startup ${startup_slot})
    set_tests_properties(flow_startup_${startup_slot} PROPERTIES
        ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")
endforeach()

qt_add_executable(tst_flow_video_translation
    tst_flow_video_translation.cpp
)
target_include_directories(tst_flow_video_translation PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_video_translation PRIVATE niratan_qml Qt6::Test
    Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineQuick)
target_compile_options(tst_flow_video_translation PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_video_translation COMMAND tst_flow_video_translation)
set_tests_properties(flow_video_translation PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_subtitle_search
    tst_flow_subtitle_search.cpp
)
target_include_directories(tst_flow_subtitle_search PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_subtitle_search PRIVATE niratan_qml Qt6::Test
    Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineQuick)
target_compile_options(tst_flow_subtitle_search PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_subtitle_search COMMAND tst_flow_subtitle_search)
set_tests_properties(flow_subtitle_search PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_season_subtitles
    tst_flow_season_subtitles.cpp
)
target_include_directories(tst_flow_season_subtitles PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_season_subtitles PRIVATE niratan_qml Qt6::Test
    Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineQuick)
target_compile_options(tst_flow_season_subtitles PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_season_subtitles COMMAND tst_flow_season_subtitles)
set_tests_properties(flow_season_subtitles PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")

qt_add_executable(tst_flow_playback
    tst_flow_playback.cpp
)
target_include_directories(tst_flow_playback PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/../viewmodels
)
target_link_libraries(tst_flow_playback PRIVATE niratan_qml Qt6::Test
    Qt6::Quick Qt6::QuickControls2 Qt6::WebEngineQuick)
target_compile_options(tst_flow_playback PRIVATE -Wall -Wextra -Wpedantic -Werror)
add_test(NAME flow_playback COMMAND tst_flow_playback)
set_tests_properties(flow_playback PROPERTIES
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QTWEBENGINE_CHROMIUM_FLAGS=--disable-gpu")
