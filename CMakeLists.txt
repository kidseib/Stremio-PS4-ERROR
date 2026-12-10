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

# The desktop (SDL2 + OpenGL ES) target and its tests are the Linux and
# macOS development build. On Windows the front end below is prism_win,
# which links ANGLE and WinHTTP instead.
if(NOT WIN32)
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

endif() # NOT WIN32

# ---------------------------------------------------------------------------
# Windows front end. The same sources as the console build where a file is
# shared; the platform, renderer and HTTP layers are the Windows ones.
# ---------------------------------------------------------------------------
if(WIN32)
    # Windows x64 front end. MSYS2 UCRT64 provides SDL2, ANGLE, FreeType,
    # HarfBuzz and libiconv; see BUILD-WINDOWS.md. Networking uses WinHTTP, a
    # Windows system library. Playback is a "not ready" seam by default;
    # -DPRISM_WINDOWS_FFMPEG=ON builds the existing FFmpeg player instead.
    option(PRISM_WINDOWS_FFMPEG "Windows: build the FFmpeg video player (software decode)" OFF)
    option(PRISM_WINDOWS_TORRENT "Windows: build the BitTorrent engine (stage 1, Winsock)" ON)
    # The torrent engine is played by the FFmpeg player, so asking for the
    # engine also asks for the player. One supported combination avoids a
    # build where the engine exists but nothing can play a magnet.
    if(PRISM_WINDOWS_TORRENT AND NOT PRISM_WINDOWS_FFMPEG)
        message(STATUS "PRISM_WINDOWS_TORRENT=ON also turns PRISM_WINDOWS_FFMPEG on")
        set(PRISM_WINDOWS_FFMPEG ON)
    endif()
    # The engine sources the app and the torrent test share (bencode, magnet
    # and sha1 are already in the app's base list).
    set(PRISM_WINDOWS_TORRENT_SOURCES
        src/torrent/cache.cpp
        src/torrent/dht.cpp
        src/torrent/net_windows.cpp
        src/torrent/torrent_stream.cpp
        src/torrent/trackers.cpp)
    if(DEFINED ENV{MINGW_PREFIX})
        list(APPEND CMAKE_PREFIX_PATH "$ENV{MINGW_PREFIX}")
        list(APPEND CMAKE_INCLUDE_PATH "$ENV{MINGW_PREFIX}/include")
        list(APPEND CMAKE_LIBRARY_PATH "$ENV{MINGW_PREFIX}/lib")
    endif()
    find_package(PkgConfig REQUIRED)
    # MSYS2 now ships SDL2 as sdl2-compat, whose pkg-config file is named
    # sdl2-compat; classic SDL2 installs use sdl2.
    pkg_search_module(SDL2 REQUIRED IMPORTED_TARGET sdl2 sdl2-compat)
    pkg_check_modules(FREETYPE REQUIRED IMPORTED_TARGET freetype2)
    pkg_check_modules(HARFBUZZ REQUIRED IMPORTED_TARGET harfbuzz)
    pkg_check_modules(ICONV REQUIRED IMPORTED_TARGET iconv)
    pkg_check_modules(ANGLE REQUIRED IMPORTED_TARGET angleproject)
    if(PRISM_WINDOWS_FFMPEG)
        # The five modules the player uses: container, codec, scaling,
        # resampling and utility.
        pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
            libavformat libavcodec libswscale libswresample libavutil)
    endif()

    add_executable(prism_win
        src/main.cpp
        src/platform/platform_windows.cpp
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
        src/core/system_profile.cpp
        src/core/data_migration.cpp
        src/core/stremio.cpp
        src/core/stream_selection.cpp
        src/core/subtitles.cpp
        src/providers/connection_store.cpp
        src/providers/jellyfin.cpp
        src/providers/plex.cpp
        src/providers/provider_client.cpp
        src/providers/youtube.cpp
        src/providers/youtube_account.cpp
        src/providers/server_discovery.cpp
        src/net/http.cpp
        src/net/http_windows.cpp
        src/net/http_win_core.cpp
        src/net/artwork.cpp
        src/net/images.cpp
        src/net/urls.cpp
        src/torrent/bencode.cpp
        src/torrent/magnet.cpp
        src/torrent/sha1.cpp
        src/ui/home_screen.cpp
        src/ui/discover_screen.cpp
        src/ui/about_screen.cpp
        src/ui/screensaver.cpp
        src/ui/view_all_screen.cpp
        src/ui/youtube_screen.cpp
        src/ui/display_settings_screen.cpp
        src/ui/card.cpp
        src/ui/components.cpp
        src/ui/text_field.cpp
        src/ui/tab_bar.cpp
        src/ui/prism.cpp
        src/ui/theme.cpp
        src/ui/search_screen.cpp
        src/ui/library_screen.cpp
        src/ui/settings_screen.cpp
        src/ui/connected_services_screen.cpp
        src/ui/plex_link_screen.cpp
        src/ui/server_discovery_screen.cpp
        src/ui/jellyfin_quick_connect_screen.cpp
        src/ui/youtube_account_screen.cpp
        src/ui/qr_code.cpp
        third_party/qrcodegen/qrcodegen.cpp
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
        src/video/video_player.cpp
        src/video/video_player_windows.cpp
    )
    set_target_properties(prism_win PROPERTIES OUTPUT_NAME prism)
    # qrcodegen draws the QR codes the console's sign-in screens show; the
    # same library and the same screen serve the Windows build.
    target_include_directories(prism_win PRIVATE third_party/stb third_party/qrcodegen)
    # user32/gdi32: PRISM_GL_DEBUG window capture (PrintWindow, GetDIBits).
    # winhttp: the system HTTP stack with Schannel TLS and the Windows proxy.
    # dxgi: the start-up profiler reads the GPU name and its memory.
    # advapi32: the CPU speed and Windows version come from the registry.
    target_link_libraries(prism_win PRIVATE PkgConfig::SDL2 PkgConfig::FREETYPE PkgConfig::HARFBUZZ
        PkgConfig::ICONV PkgConfig::ANGLE user32 gdi32 winhttp dxgi advapi32)
    if(PRISM_WINDOWS_FFMPEG)
        target_sources(prism_win PRIVATE
            src/video/video_ffmpeg.cpp
            src/net/range_reader.cpp
            src/net/byte_source.cpp)
        target_link_libraries(prism_win PRIVATE PkgConfig::FFMPEG)
        target_compile_definitions(prism_win PRIVATE PRISM_WINDOWS_FFMPEG)
    endif()
    if(PRISM_WINDOWS_TORRENT)
        # The Winsock port of src/torrent (stage 1), beside the HTTP byte
        # source the FFmpeg block added.
        target_sources(prism_win PRIVATE ${PRISM_WINDOWS_TORRENT_SOURCES})
        target_link_libraries(prism_win PRIVATE ws2_32)
        target_compile_definitions(prism_win PRIVATE PRISM_WINDOWS_TORRENT)
    else()
        # No engine in this build: ByteSource and stream_selection refuse
        # magnet links instead of handing them to FFmpeg.
        target_compile_definitions(prism_win PRIVATE PRISM_NO_TORRENT)
    endif()
    target_compile_options(prism_win PRIVATE -Wall -Wno-unused-function)
    target_compile_definitions(prism_win PRIVATE APP_VERSION="${APP_VERSION}")
    # Artwork stays on stb (PNG/JPEG) only when FFmpeg is absent. Metahub serves
    # many newer posters as WebP, and stb cannot decode it, so an FFmpeg build
    # must keep the WebP path: without it those cards show a letter instead of
    # the poster.
    if(NOT PRISM_WINDOWS_FFMPEG)
        target_compile_definitions(prism_win PRIVATE STREMIO_NO_IMAGE_FFMPEG)
    endif()
    if(STREMIO_DEV)
        target_compile_definitions(prism_win PRIVATE STREMIO_DEV)
    endif()

    add_custom_command(TARGET prism_win POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_SOURCE_DIR}/assets $<TARGET_FILE_DIR:prism_win>/assets
        COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/sce_sys/icon0.png $<TARGET_FILE_DIR:prism_win>/icon0.png)

    # ANGLE and SDL2 DLLs, when they are visible to CMake (MSYS2 prefixes are).
    # SDL3.dll is needed too: MSYS2's SDL2 is sdl2-compat on top of SDL3.
    function(prism_copy_dll name)
        string(MAKE_C_IDENTIFIER "PRISM_DLL_${name}" cache_var)
        find_file(${cache_var} NAMES ${name})
        if(${cache_var})
            add_custom_command(TARGET prism_win POST_BUILD
                COMMAND ${CMAKE_COMMAND} -E copy_if_different ${${cache_var}} $<TARGET_FILE_DIR:prism_win>)
        endif()
    endfunction()
    prism_copy_dll(libEGL.dll)
    prism_copy_dll(libGLESv2.dll)
    prism_copy_dll(SDL2.dll)
    prism_copy_dll(SDL3.dll)

    if(PRISM_WINDOWS_FFMPEG)
        # Copy the five FFmpeg runtime DLLs next to prism.exe. The MSYS2
        # ffmpeg .pc files have no bindir (checked with 9.1), so derive it
        # from the prefix and the link/include dirs CMake already resolved.
        pkg_get_variable(FFMPEG_PREFIX libavformat prefix)
        set(FFMPEG_BIN_CANDIDATES)
        if(FFMPEG_PREFIX)
            list(APPEND FFMPEG_BIN_CANDIDATES "${FFMPEG_PREFIX}/bin")
        endif()
        if(DEFINED ENV{MINGW_PREFIX})
            list(APPEND FFMPEG_BIN_CANDIDATES "$ENV{MINGW_PREFIX}/bin")
        endif()
        get_target_property(FFMPEG_LINK_DIRS PkgConfig::FFMPEG INTERFACE_LINK_DIRECTORIES)
        if(FFMPEG_LINK_DIRS)
            foreach(dir ${FFMPEG_LINK_DIRS})
                get_filename_component(prefix "${dir}/.." ABSOLUTE)
                list(APPEND FFMPEG_BIN_CANDIDATES "${prefix}/bin")
            endforeach()
        endif()
        get_target_property(FFMPEG_INCLUDE_DIRS PkgConfig::FFMPEG INTERFACE_INCLUDE_DIRECTORIES)
        if(FFMPEG_INCLUDE_DIRS)
            foreach(dir ${FFMPEG_INCLUDE_DIRS})
                get_filename_component(prefix "${dir}/.." ABSOLUTE)
                list(APPEND FFMPEG_BIN_CANDIDATES "${prefix}/bin")
            endforeach()
        endif()
        list(REMOVE_DUPLICATES FFMPEG_BIN_CANDIDATES)
        set(FFMPEG_DLLS)
        foreach(ffmpeg_module avformat avcodec avutil swscale swresample)
            set(found FALSE)
            foreach(bindir ${FFMPEG_BIN_CANDIDATES})
                file(GLOB candidate "${bindir}/${ffmpeg_module}-*.dll")
                if(candidate)
                    list(APPEND FFMPEG_DLLS ${candidate})
                    set(found TRUE)
                    break()
                endif()
            endforeach()
            if(NOT found)
                message(FATAL_ERROR "PRISM_WINDOWS_FFMPEG: ${ffmpeg_module}-*.dll not found in ${FFMPEG_BIN_CANDIDATES}; install mingw-w64-ucrt-x86_64-ffmpeg")
            endif()
        endforeach()
        add_custom_command(TARGET prism_win POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${FFMPEG_DLLS}
                $<TARGET_FILE_DIR:prism_win>)
    endif()

    # Everything the program loads at run time, beside it, after every build.
    # The list comes from the import tables (tools/copy_runtime_dlls.py), so a
    # new dependency ships without anyone editing a list, and an import that
    # cannot be satisfied fails the build instead of failing later on the
    # owner's PC with "libfoo.dll was not found".
    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        set(PRISM_RUNTIME_BIN_DIRS)
        if(DEFINED ENV{MINGW_PREFIX})
            list(APPEND PRISM_RUNTIME_BIN_DIRS "$ENV{MINGW_PREFIX}/bin")
        endif()
        foreach(module SDL2 ANGLE FREETYPE HARFBUZZ ICONV)
            foreach(dir ${${module}_LIBRARY_DIRS})
                get_filename_component(prefix "${dir}/.." ABSOLUTE)
                list(APPEND PRISM_RUNTIME_BIN_DIRS "${prefix}/bin")
            endforeach()
        endforeach()
        find_file(PRISM_SDL2_DLL NAMES SDL2.dll)
        if(PRISM_SDL2_DLL)
            get_filename_component(sdl2_bin "${PRISM_SDL2_DLL}" DIRECTORY)
            list(APPEND PRISM_RUNTIME_BIN_DIRS "${sdl2_bin}")
        endif()
        list(REMOVE_DUPLICATES PRISM_RUNTIME_BIN_DIRS)
        add_custom_command(TARGET prism_win POST_BUILD
            COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/tools/copy_runtime_dlls.py
                $<TARGET_FILE:prism_win> ${PRISM_RUNTIME_BIN_DIRS}
            COMMENT "Copying every runtime DLL the program imports"
            VERBATIM)
    else()
        message(WARNING "Python 3 not found: the output folder will not get all its runtime DLLs")
    endif()

    # Headless HTTP self-test: a local Python server drives the real WinHTTP
    # backend (GET, POST, headers, redirects, ranges, failures). The fixed
    # self-signed certificate in tests/fixtures exercises the certificate
    # check; no account or internet access is needed.
    add_executable(prism_win_http_test
        tests/http_win_local.cpp
        src/net/http_windows.cpp
        src/net/http_win_core.cpp
        src/net/urls.cpp
    )
    set_target_properties(prism_win_http_test PROPERTIES OUTPUT_NAME prism_http_test)
    target_link_libraries(prism_win_http_test PRIVATE winhttp)
    target_compile_options(prism_win_http_test PRIVATE -Wall -Wno-unused-function)
    target_compile_definitions(prism_win_http_test PRIVATE APP_VERSION="${APP_VERSION}")
    enable_testing()

    # Stage-1 torrent test: no swarm and no internet. It checks a known
    # magnet, the info-hash of a known .torrent, DNS, and a loopback TCP
    # connection through src/torrent/net_windows.cpp.
    if(PRISM_WINDOWS_TORRENT)
        add_executable(prism_win_torrent_test
            tests/torrent_win_local.cpp
            src/torrent/bencode.cpp
            src/torrent/magnet.cpp
            src/torrent/sha1.cpp
            ${PRISM_WINDOWS_TORRENT_SOURCES}
            src/net/urls.cpp
            src/core/system_profile.cpp
            src/core/json.cpp
        )
        set_target_properties(prism_win_torrent_test PROPERTIES OUTPUT_NAME prism_torrent_test)
        target_link_libraries(prism_win_torrent_test PRIVATE ws2_32 dxgi advapi32)
        target_compile_options(prism_win_torrent_test PRIVATE -Wall -Wno-unused-function)
        target_compile_definitions(prism_win_torrent_test PRIVATE APP_VERSION="${APP_VERSION}")
        add_test(NAME torrent_win_local COMMAND $<TARGET_FILE:prism_win_torrent_test>)
        set_tests_properties(torrent_win_local PROPERTIES TIMEOUT 30)
    endif()

    # Start-up profile test: fake hardware numbers only, no machine, window or
    # network. The same file runs on a Linux host for a quick check.
    add_executable(prism_win_profile_test
        tests/profile_win_local.cpp
        src/core/system_profile.cpp
        src/core/json.cpp
    )
    set_target_properties(prism_win_profile_test PROPERTIES OUTPUT_NAME prism_profile_test)
    target_link_libraries(prism_win_profile_test PRIVATE dxgi advapi32)
    target_compile_options(prism_win_profile_test PRIVATE -Wall -Wno-unused-function)
    target_compile_definitions(prism_win_profile_test PRIVATE APP_VERSION="${APP_VERSION}")
    add_test(NAME profile_win_local COMMAND $<TARGET_FILE:prism_win_profile_test>)
    set_tests_properties(profile_win_local PROPERTIES TIMEOUT 30)

    find_package(Python3 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        # The live Jellyfin client over WinHTTP, against tools/mock_jellyfin.py:
        # sign-in, libraries, items, details, artwork, playback negotiation and
        # the film bytes. Same test source as the desktop jellyfin_live target,
        # so the Windows build keeps proving this path with no live server and
        # no account. The mock is the only Jellyfin server needed.
        add_executable(prism_win_jellyfin_test
            tests/jellyfin_live.cpp
            tests/live_platform_windows.cpp
            src/providers/connection_store.cpp
            src/providers/jellyfin.cpp
            src/net/http.cpp
            src/net/http_windows.cpp
            src/net/http_win_core.cpp
            src/net/urls.cpp
            src/core/json.cpp
        )
        set_target_properties(prism_win_jellyfin_test PROPERTIES OUTPUT_NAME jellyfin_win_local)
        target_link_libraries(prism_win_jellyfin_test PRIVATE winhttp ws2_32)
        target_compile_options(prism_win_jellyfin_test PRIVATE -Wall -Wno-unused-function)
        target_compile_definitions(prism_win_jellyfin_test PRIVATE APP_VERSION="${APP_VERSION}")
        add_test(NAME jellyfin_win_local COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/jellyfin_win_fixture.py $<TARGET_FILE:prism_win_jellyfin_test>)
        set_tests_properties(jellyfin_win_local PROPERTIES TIMEOUT 180)
        add_test(NAME http_win_local COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/http_win_fixture.py $<TARGET_FILE:prism_win_http_test>)
        set_tests_properties(http_win_local PROPERTIES TIMEOUT 90)
    endif()
else()

find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET sdl2 glesv2 freetype2 harfbuzz libcurl libavformat libavcodec libswscale libswresample libavutil)

# The torrent engine (src/torrent), shared by the app and tools/torrent_fetch.
set(TORRENT_SOURCES
    src/torrent/bencode.cpp
    src/torrent/cache.cpp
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
    src/core/system_profile.cpp
    src/core/data_migration.cpp
    src/core/stremio.cpp
    src/core/stream_selection.cpp
    src/core/subtitles.cpp
    src/providers/connection_store.cpp
    src/providers/jellyfin.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/artwork.cpp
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
    src/ui/text_field.cpp
    src/ui/tab_bar.cpp
    src/ui/prism.cpp
    src/ui/theme.cpp
    src/ui/search_screen.cpp
    src/ui/library_screen.cpp
    src/ui/settings_screen.cpp
    src/ui/connected_services_screen.cpp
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
target_include_directories(stremio_ps4 PRIVATE third_party/stb)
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
    src/core/system_profile.cpp
    src/core/json.cpp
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
        tests/test_ui_mouse.cpp
        tests/test_chip_window.cpp
        tests/test_text_field.cpp
        src/ui/text_field.cpp
        tests/test_models.cpp
        tests/test_artwork.cpp
        tests/test_nav_policy.cpp
        tests/test_nv12.cpp
        tests/test_video_watchdog.cpp
        tests/test_audio_timing.cpp
        tests/test_subtitles_markup.cpp
        tests/test_profile_diagnostics.cpp
        tests/test_providers.cpp
        tests/test_resolver.cpp
        tests/test_confirmed.cpp
        tests/test_collections.cpp
        tests/test_screensaver.cpp
        tests/test_profile_controls.cpp
        tests/test_access_policy.cpp
        tests/test_failure.cpp
        tests/test_http_win.cpp
        tests/test_sha256.cpp
        tests/test_unified.cpp
        tests/test_stremio.cpp
        tests/test_stream_selection.cpp
        tests/test_subtitles.cpp
        tests/test_torrent.cpp
        tests/test_urls.cpp
        src/net/urls.cpp
        src/net/http_win_core.cpp
        src/net/range_reader.cpp
        src/net/artwork.cpp
        src/core/system_profile.cpp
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
        src/render/bidi.cpp
        src/ui/theme.cpp
    )
    target_link_libraries(stremio_ps4_tests PRIVATE PkgConfig::DEPS)
    target_compile_options(stremio_ps4_tests PRIVATE -Wall -Wno-unused-function)
    add_test(NAME unit COMMAND stremio_ps4_tests)


# Live client test: the real Jellyfin client over the real HTTP backend,
# against tools/mock_jellyfin.py (see the desktop CI job).
add_executable(jellyfin_live
    tests/jellyfin_live.cpp
    tests/live_platform.cpp
    src/providers/connection_store.cpp
    src/providers/jellyfin.cpp
    src/net/http.cpp
    src/net/http_curl.cpp
    src/net/urls.cpp
    src/core/json.cpp
)
target_link_libraries(jellyfin_live PRIVATE PkgConfig::DEPS)
target_compile_options(jellyfin_live PRIVATE -Wall -Wno-unused-function)
target_compile_definitions(jellyfin_live PRIVATE APP_VERSION="${APP_VERSION}")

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

        # The Windows HTTP policy over a local server. On Linux this uses a
        # small test socket transport; on Windows the same test source and
        # fixture run against WinHTTP (see the WIN32 block). This makes the
        # Windows redirect/header/range rules testable in a headless sandbox.
        add_executable(http_win_local
            tests/http_win_local.cpp
            tests/http_win_socket.cpp
            src/net/http_win_core.cpp
            src/net/urls.cpp
        )
        target_compile_options(http_win_local PRIVATE -Wall -Wno-unused-function)
        target_compile_definitions(http_win_local PRIVATE APP_VERSION="${APP_VERSION}")
        add_test(NAME http_win_local COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/http_win_fixture.py $<TARGET_FILE:http_win_local>)
        set_tests_properties(http_win_local PROPERTIES TIMEOUT 30)

    endif()
endif()

endif() # WIN32
