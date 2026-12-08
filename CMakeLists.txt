# Desktop build (SDL2 + OpenGL ES 2) of Stremio PS4, for development, and the
# unit tests. The PS4 package is built with Makefile.ps4 instead (see
# BUILDING.md).
#
#   cmake -S . -B build && cmake --build build -j && build/stremio_ps4
#   ctest --test-dir build --output-on-failure
#
# -DSTREMIO_DEV=ON adds developer tools: demo session (STREMIO_PS4_DEMO=1),
# extra add-ons (STREMIO_PS4_DEMO_ADDONS), scripted runs with screenshots
# (STREMIO_PS4_SCRIPT) and an fps overlay.
cmake_minimum_required(VERSION 3.17)
file(STRINGS VERSION APP_VERSION LIMIT_COUNT 1)
project(stremio_ps4 VERSION ${APP_VERSION} LANGUAGES CXX)
option(STREMIO_DEV "Developer tools (demo session, scripted runs)" OFF)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET sdl2 glesv2 freetype2 harfbuzz libcurl libavformat libavcodec libswscale libswresample libavutil)

# The torrent engine (src/torrent), shared by the app and tools/torrent_fetch.
set(TORRENT_SOURCES
    src/torrent/bencode.cpp
    src/torrent/dht.cpp
    src/torrent/magnet.cpp
    src/torrent/net.cpp
    src/torrent/sha1.cpp
    src/torrent/torrent_stream.cpp
    src/torrent/trackers.cpp
)

add_executable(stremio_ps4
    src/main.cpp
    src/platform/platform_desktop.cpp
    src/render/renderer.cpp
    src/render/font.cpp
    src/render/bidi.cpp
    src/core/charset.cpp
    src/core/json.cpp
    src/core/media_resolver.cpp
    src/core/confirmed_matches.cpp
    src/core/collections.cpp
  src/core/models.cpp
    src/core/failure.cpp
    src/core/sha256.cpp
    src/core/unified.cpp
    src/core/profile_controls.cpp
    src/core/access_policy.cpp
    src/core/diagnostics.cpp
    src/core/data_migration.cpp
    src/core/stremio.cpp
    src/core/stream_selection.cpp
    src/core/subtitles.cpp
    src/providers/connection_store.cpp
    src/providers/jellyfin.cpp
    src/providers/plex.cpp
    src/providers/server_discovery.cpp
    src/providers/youtube.cpp
    src/providers/youtube_account.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/images.cpp
    src/net/range_reader.cpp
    src/net/byte_source.cpp
    src/net/urls.cpp
    ${TORRENT_SOURCES}
    src/ui/home_screen.cpp
    src/ui/discover_screen.cpp
    src/ui/about_screen.cpp
    src/ui/screensaver.cpp
	src/ui/view_all_screen.cpp
    src/ui/display_settings_screen.cpp
  src/ui/card.cpp
    src/ui/components.cpp
    src/ui/tab_bar.cpp
    src/ui/prism.cpp
    src/ui/theme.cpp
    src/ui/search_screen.cpp
    src/ui/library_screen.cpp
    src/ui/settings_screen.cpp
    src/ui/connected_services_screen.cpp
    src/ui/youtube_account_screen.cpp
    src/ui/qr_code.cpp
    third_party/qrcodegen/qrcodegen.cpp
    src/ui/plex_link_screen.cpp
    src/ui/jellyfin_quick_connect_screen.cpp
    src/ui/server_discovery_screen.cpp
    src/ui/keyboard_screen.cpp
    src/ui/provider_screen.cpp
  src/ui/provider_details_screen.cpp
  src/ui/provider_play.cpp
  src/ui/source_picker.cpp
    src/ui/login_screen.cpp
    src/ui/profile_screen.cpp
    src/ui/profile_controls_screen.cpp
    src/ui/details_screen.cpp
    src/ui/player_screen.cpp
    src/video/video_ffmpeg.cpp
    src/video/video_player.cpp
)
target_include_directories(stremio_ps4 PRIVATE third_party/stb third_party/qrcodegen)
target_link_libraries(stremio_ps4 PRIVATE PkgConfig::DEPS)
target_compile_options(stremio_ps4 PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(stremio_ps4 PRIVATE APP_VERSION="${APP_VERSION}")
if(STREMIO_DEV)
    target_compile_definitions(stremio_ps4 PRIVATE STREMIO_DEV)
endif()

# Assets next to the executable (platform::asset_path uses the exe folder),
# and the PS4 tile as the window icon.
add_custom_command(TARGET stremio_ps4 POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:stremio_ps4>/assets
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/sce_sys/icon0.png $<TARGET_FILE_DIR:stremio_ps4>/icon0.png)

# Command-line torrent client for engine development: streams a magnet link's
# file like the player would and reports timings (see tools/torrent_fetch.cpp).
add_executable(torrent_fetch
    tools/torrent_fetch.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/urls.cpp
    ${TORRENT_SOURCES}
)
target_link_libraries(torrent_fetch PRIVATE PkgConfig::DEPS)
target_compile_options(torrent_fetch PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(torrent_fetch PRIVATE APP_VERSION="${APP_VERSION}")

# Unit tests: the platform-independent code, plus the Stremio facade against
# fake platform / HTTP layers (tests/fakes.cpp). No window, network or PS4.
option(STREMIO_TESTS "Build the unit tests" ON)
if(STREMIO_TESTS)
    enable_testing()
    add_executable(stremio_ps4_tests
        tests/main.cpp
        tests/fakes.cpp
        tests/test_bidi.cpp
        tests/test_charset.cpp
        tests/test_data_migration.cpp
        tests/test_http_range.cpp
        tests/test_json.cpp
        tests/test_theme.cpp
        tests/test_chip_window.cpp
        tests/test_models.cpp
        tests/test_nav_policy.cpp
        tests/test_nv12.cpp
        tests/test_video_watchdog.cpp
        tests/test_audio_timing.cpp
        tests/test_subtitles_markup.cpp
        tests/test_profile_diagnostics.cpp
        tests/test_providers.cpp
        tests/test_youtube.cpp
        tests/test_youtube_account.cpp
        tests/test_qr.cpp
        tests/test_resolver.cpp
        tests/test_confirmed.cpp
        tests/test_collections.cpp
        tests/test_screensaver.cpp
        tests/test_profile_controls.cpp
        tests/test_access_policy.cpp
        tests/test_failure.cpp
        tests/test_sha256.cpp
        tests/test_unified.cpp
        tests/test_stremio.cpp
        tests/test_stream_selection.cpp
        tests/test_playback_stats.cpp
        tests/test_subtitles.cpp
        tests/test_torrent.cpp
        tests/test_urls.cpp
        src/net/urls.cpp
        src/net/range_reader.cpp
        src/torrent/bencode.cpp
        src/torrent/magnet.cpp
        src/torrent/sha1.cpp
        src/core/sha256.cpp
        src/core/unified.cpp
        src/core/access_policy.cpp
        src/core/json.cpp
        src/core/models.cpp
        src/core/media_resolver.cpp
            src/core/confirmed_matches.cpp
        src/core/collections.cpp
        src/core/failure.cpp
        src/core/profile_controls.cpp
        src/core/diagnostics.cpp
        src/core/data_migration.cpp
        src/core/stremio.cpp
        src/core/stream_selection.cpp
        src/core/subtitles.cpp
        src/core/charset.cpp
        src/providers/connection_store.cpp
        src/providers/jellyfin.cpp
    src/providers/plex.cpp
    src/providers/server_discovery.cpp
    src/providers/youtube.cpp
    src/providers/youtube_account.cpp
        src/ui/qr_code.cpp
        third_party/qrcodegen/qrcodegen.cpp
        src/torrent/net.cpp
        src/render/bidi.cpp
        src/ui/theme.cpp
    )
    target_include_directories(stremio_ps4_tests PRIVATE third_party/qrcodegen)
    target_link_libraries(stremio_ps4_tests PRIVATE PkgConfig::DEPS)
    target_compile_options(stremio_ps4_tests PRIVATE -Wall -Wno-unused-function)
    add_test(NAME unit COMMAND stremio_ps4_tests)


# Live client test: the real Jellyfin client over the real HTTP backend,
# against tools/mock_jellyfin.py (see the desktop CI job).
add_executable(youtube_live
    tests/youtube_live.cpp
    tests/live_platform.cpp
    src/providers/youtube.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/urls.cpp
    src/core/json.cpp
)
target_link_libraries(youtube_live PRIVATE PkgConfig::DEPS)
target_compile_options(youtube_live PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(youtube_live PRIVATE APP_VERSION="${APP_VERSION}")

add_executable(jellyfin_live
    tests/jellyfin_live.cpp
    tests/live_platform.cpp
    src/providers/connection_store.cpp
    src/providers/jellyfin.cpp
    src/providers/plex.cpp
    src/providers/youtube.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/urls.cpp
    src/core/json.cpp
)
target_link_libraries(jellyfin_live PRIVATE PkgConfig::DEPS)
target_compile_options(jellyfin_live PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(jellyfin_live PRIVATE APP_VERSION="${APP_VERSION}")

add_executable(plex_live
    tests/plex_live.cpp
    tests/live_platform.cpp
    src/providers/connection_store.cpp
    src/providers/jellyfin.cpp
    src/providers/plex.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/urls.cpp
    src/core/json.cpp
)
target_link_libraries(plex_live PRIVATE PkgConfig::DEPS)
target_compile_options(plex_live PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(plex_live PRIVATE APP_VERSION="${APP_VERSION}")

    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_executable(stremio_http_transport_fixture
            tests/http_transport_fixture.cpp
            src/net/http_curl.cpp
            src/net/urls.cpp
        )
        target_link_libraries(stremio_http_transport_fixture PRIVATE PkgConfig::DEPS)
        add_test(NAME http_transport COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/http_transport_fixture.py
            $<TARGET_FILE:stremio_http_transport_fixture>)
        set_tests_properties(http_transport PROPERTIES TIMEOUT 20)
        add_test(NAME plex_live COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/plex_live_runner.py
            $<TARGET_FILE:plex_live> ${CMAKE_CURRENT_SOURCE_DIR})
        set_tests_properties(plex_live PROPERTIES TIMEOUT 40)
    endif()
endif()
