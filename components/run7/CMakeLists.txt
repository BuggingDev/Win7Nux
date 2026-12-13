cmake_minimum_required(VERSION 3.20)
project(run7 VERSION 1.2.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)
pkg_check_modules(DEPS REQUIRED IMPORTED_TARGET
    wayland-client>=1.22
    xkbcommon>=1.0
    cairo>=1.16
    pangocairo>=1.44
    glib-2.0>=2.74
    gio-2.0>=2.74
    gio-unix-2.0>=2.74
    libcurl>=7.68
    json-glib-1.0>=1.6
)

# Wayland protocols: the generated code is compiled in. The layer shell's
# definition comes with Run7 (protocols/), the rest from the system.
pkg_get_variable(WAYLAND_PROTOCOLS_DIR wayland-protocols pkgdatadir)
pkg_get_variable(WAYLAND_SCANNER wayland-scanner wayland_scanner)
find_path(PLASMA_PROTOCOLS_DIR blur.xml PATHS /usr/share/plasma-wayland-protocols /usr/local/share/plasma-wayland-protocols REQUIRED)
if(NOT WAYLAND_PROTOCOLS_DIR OR NOT WAYLAND_SCANNER)
    message(FATAL_ERROR "wayland-protocols and wayland-scanner are needed to build Run7")
endif()
set(PROTOCOLS
    ${WAYLAND_PROTOCOLS_DIR}/stable/xdg-shell/xdg-shell.xml
    ${WAYLAND_PROTOCOLS_DIR}/stable/viewporter/viewporter.xml
    ${WAYLAND_PROTOCOLS_DIR}/unstable/tablet/tablet-unstable-v2.xml
    ${WAYLAND_PROTOCOLS_DIR}/unstable/xdg-output/xdg-output-unstable-v1.xml
    ${WAYLAND_PROTOCOLS_DIR}/staging/cursor-shape/cursor-shape-v1.xml
    ${WAYLAND_PROTOCOLS_DIR}/staging/fractional-scale/fractional-scale-v1.xml
    ${WAYLAND_PROTOCOLS_DIR}/staging/xdg-activation/xdg-activation-v1.xml
    ${WAYLAND_PROTOCOLS_DIR}/staging/ext-background-effect/ext-background-effect-v1.xml
    ${CMAKE_CURRENT_SOURCE_DIR}/protocols/wlr-layer-shell-unstable-v1.xml
    ${PLASMA_PROTOCOLS_DIR}/blur.xml
)
set(PROTOCOL_SOURCES)
foreach(xml ${PROTOCOLS})
    get_filename_component(name ${xml} NAME_WE)
    add_custom_command(OUTPUT ${name}-client.h
        COMMAND ${WAYLAND_SCANNER} client-header ${xml} ${name}-client.h DEPENDS ${xml})
    add_custom_command(OUTPUT ${name}-protocol.c
        COMMAND ${WAYLAND_SCANNER} private-code ${xml} ${name}-protocol.c DEPENDS ${xml})
    list(APPEND PROTOCOL_SOURCES ${CMAKE_CURRENT_BINARY_DIR}/${name}-client.h ${CMAKE_CURRENT_BINARY_DIR}/${name}-protocol.c)
endforeach()

add_executable(run7
    src/main.c
    src/ui.c
    src/wl.c
    src/svg.c
    src/frames.c
    src/draw.c
    src/entry.c
    src/apps.c
    src/plugin.c
    src/search.c
    src/calc.c
    src/icons.c
    src/launch.c
    src/chat.c
    src/gemini.c
    src/tools.c
    src/file-history.c
    src/jobs.c
    src/local.c
    src/content.c
    src/clipboard.c
    src/browser-share.c
    src/web.c
    src/mcp.c
    src/danger.c
    src/focus.c
    src/settings.c
    ${PROTOCOL_SOURCES}
)
target_include_directories(run7 PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(run7 PRIVATE G_LOG_DOMAIN="run7" RUN7_VERSION="${PROJECT_VERSION}"
    RUN7_ACTIONS_PROGRAM="${CMAKE_INSTALL_FULL_BINDIR}/run7-actions"
    RUN7_BROWSER_MANIFEST="${CMAKE_INSTALL_FULL_DATADIR}/run7/browser/io.github.buggingdev.run7.json" _GNU_SOURCE)
target_compile_options(run7 PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
target_link_options(run7 PRIVATE -Wl,--as-needed -Wl,-O1)
target_link_libraries(run7 PRIVATE PkgConfig::DEPS m ${CMAKE_DL_LIBS})

# Coverage-guided fuzz targets for GCC, under AddressSanitizer and UBSan:
# cmake -DRUN7_FUZZ=ON, then tests/fuzz/run.sh (see tests/fuzz/engine.c)
option(RUN7_FUZZ "Build the fuzz targets" OFF)
if(RUN7_FUZZ)
    set(FUZZ_SANITIZE -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer -g -O1)
    # What the targets call but do not test, without coverage; each target
    # links only the parts it needs, and its own copy of the code under test
    add_library(run7_fuzz_support STATIC
        tests/fuzz/engine.c
        src/svg.c src/frames.c src/draw.c src/entry.c src/apps.c src/plugin.c src/search.c src/calc.c
        src/icons.c src/launch.c src/chat.c src/gemini.c src/tools.c src/file-history.c src/local.c src/browser-share.c
        src/content.c src/clipboard.c src/jobs.c
        src/web.c src/mcp.c src/danger.c src/focus.c src/settings.c
    )
    target_compile_definitions(run7_fuzz_support PUBLIC G_LOG_DOMAIN="run7" RUN7_VERSION="${PROJECT_VERSION}" _GNU_SOURCE)
    target_compile_options(run7_fuzz_support PUBLIC ${FUZZ_SANITIZE} -Wall -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_options(run7_fuzz_support PUBLIC -fsanitize=address,undefined)
    target_link_libraries(run7_fuzz_support PUBLIC PkgConfig::DEPS m ${CMAKE_DL_LIBS})
    foreach(target plugin icons desktop markdown gemini calc entry danger web mcp)
        add_executable(fuzz-${target} tests/fuzz/${target}.c)
        target_compile_options(fuzz-${target} PRIVATE -fsanitize-coverage=trace-pc -Wno-unused-function)
        target_link_libraries(fuzz-${target} PRIVATE run7_fuzz_support)
    endforeach()
endif()

# Unit tests: cmake -DRUN7_TESTS=ON, then ctest or build/danger-test
option(RUN7_TESTS "Build the unit tests" OFF)
if(RUN7_TESTS)
    enable_testing()
    pkg_check_modules(GLIB REQUIRED IMPORTED_TARGET glib-2.0>=2.74)
    add_executable(danger-test tests/danger-test.c src/danger.c)
    target_compile_definitions(danger-test PRIVATE _GNU_SOURCE)
    target_compile_options(danger-test PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(danger-test PRIVATE PkgConfig::GLIB)
    add_test(NAME danger COMMAND danger-test)
    # The tools, without a window: what it links is what they call
    add_executable(tools-test tests/tools-test.c
        src/tools.c src/file-history.c src/jobs.c src/local.c src/browser-share.c src/content.c src/clipboard.c src/web.c src/mcp.c src/danger.c
        src/focus.c src/search.c src/apps.c src/plugin.c src/calc.c src/icons.c src/svg.c
        src/frames.c src/draw.c src/launch.c src/settings.c)
    target_compile_definitions(tools-test PRIVATE G_LOG_DOMAIN="run7" RUN7_VERSION="${PROJECT_VERSION}" _GNU_SOURCE)
    target_compile_options(tools-test PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(tools-test PRIVATE PkgConfig::DEPS m ${CMAKE_DL_LIBS})
    add_test(NAME tools COMMAND tools-test)
    # The chat's blocks; chat.c comes in through the test's own #include
    add_executable(chat-test tests/chat-test.c
        src/search.c src/apps.c src/plugin.c src/calc.c src/icons.c src/svg.c src/frames.c src/draw.c src/launch.c
        src/settings.c)
    target_compile_definitions(chat-test PRIVATE G_LOG_DOMAIN="run7" RUN7_VERSION="${PROJECT_VERSION}" _GNU_SOURCE)
    target_compile_options(chat-test PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(chat-test PRIVATE PkgConfig::DEPS m ${CMAKE_DL_LIBS})
    add_test(NAME chat COMMAND chat-test)
    # Which web addresses may be read, and what Gemini's grounded replies say
    add_executable(web-test tests/web-test.c src/web.c)
    target_compile_definitions(web-test PRIVATE _GNU_SOURCE)
    target_compile_options(web-test PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(web-test PRIVATE PkgConfig::DEPS)
    add_test(NAME web COMMAND web-test)
    # MCP: JSON-RPC and server-sent events, schemas, results; with
    # RUN7_MCP_MOCK set, a round trip with tests/mcp-mock.py too
    add_executable(mcp-test tests/mcp-test.c src/mcp.c src/web.c src/settings.c)
    target_compile_definitions(mcp-test PRIVATE G_LOG_DOMAIN="run7" RUN7_VERSION="${PROJECT_VERSION}" _GNU_SOURCE)
    target_compile_options(mcp-test PRIVATE -Wall -Wextra -Wno-unused-parameter -Wno-missing-field-initializers)
    target_link_libraries(mcp-test PRIVATE PkgConfig::DEPS)
    add_test(NAME mcp COMMAND mcp-test)
endif()

install(TARGETS run7 DESTINATION ${CMAKE_INSTALL_BINDIR})
install(PROGRAMS data/run7-actions DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/run7.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES data/run7-autostart.desktop DESTINATION ${CMAKE_INSTALL_FULL_SYSCONFDIR}/xdg/autostart RENAME run7.desktop)

set(RUN7_BROWSER_DIR "${CMAKE_INSTALL_DATADIR}/run7/browser")
configure_file(data/run7-browser-host.in run7-browser-host @ONLY)
configure_file(data/io.github.buggingdev.run7.json.in io.github.buggingdev.run7.json @ONLY)
add_custom_command(OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/run7-browser.xpi"
    COMMAND ${CMAKE_COMMAND} -E tar cf "${CMAKE_CURRENT_BINARY_DIR}/run7-browser.xpi"
        --format=zip manifest.json popup.html popup.js background.js page-content.js
    DEPENDS browser/manifest.json browser/popup.html browser/popup.js browser/background.js browser/page-content.js
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/browser")
add_custom_target(run7-browser ALL DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/run7-browser.xpi")
install(PROGRAMS "${CMAKE_CURRENT_BINARY_DIR}/run7-browser-host" DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(FILES "${CMAKE_CURRENT_BINARY_DIR}/io.github.buggingdev.run7.json"
    "${CMAKE_CURRENT_BINARY_DIR}/run7-browser.xpi" DESTINATION "${RUN7_BROWSER_DIR}")
