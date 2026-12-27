cmake_minimum_required(VERSION 3.21)
project(TlcLoads VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(MSVC)
    add_compile_options(/permissive-)
endif()
set(CMAKE_AUTOMOC ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Qml Quick QuickControls2 Network Test
)
find_package(Python3 COMPONENTS Interpreter QUIET)
find_program(NODE_EXECUTABLE NAMES node)

qt_standard_project_setup()

# Platform storage adapter: POSIX on Linux, Win32-safe QFile/QSaveFile on Windows.
set(TLC_STORAGE_SOURCE src/local_storage.cpp)
if(WIN32)
    set(TLC_STORAGE_SOURCE src/platform/windows/local_storage_windows.cpp)
endif()

qt_add_executable(tlc-loads
    src/main.cpp
    src/backend.cpp
    src/api_client.cpp
    src/challenge_server.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)

qt_add_resources(tlc-loads "qml"
    PREFIX "/qml"
    BASE src
    FILES
        src/Main.qml
        src/components/LoadCard.qml
        src/components/DetailPane.qml
        src/components/DetailRow.qml
        src/components/FilterButton.qml
        src/components/SchematicMap.qml
        src/components/MapBoardView.qml
        src/components/LoadTable.qml
        src/components/map_zoom.js
        src/components/map_clusters.js
        src/components/map_highlight.js
        src/components/RouteSchematic.qml
        src/components/PostLoadDialog.qml
        src/components/BookLoadDialog.qml
)

qt_add_resources(tlc-loads "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)

target_link_libraries(tlc-loads PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
)
target_include_directories(tlc-loads PRIVATE src)

set_target_properties(tlc-loads PROPERTIES OUTPUT_NAME "tlc-loads")

qt_add_executable(tlc-loads-tests
    tests/test_core.cpp
    src/backend.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
target_include_directories(tlc-loads-tests PRIVATE src)
target_link_libraries(tlc-loads-tests PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Test
    Qt6::Quick
)
set_target_properties(tlc-loads-tests PROPERTIES OUTPUT_NAME "tlc-loads-tests")
target_compile_definitions(tlc-loads-tests PRIVATE TLC_GEO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/geo" TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
qt_add_resources(tlc-loads-tests "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)

qt_add_executable(tlc-loads-parity-tests
    tests/test_parity.cpp
    src/backend.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
target_include_directories(tlc-loads-parity-tests PRIVATE src)
target_link_libraries(tlc-loads-parity-tests PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Test
    Qt6::Quick
)
set_target_properties(tlc-loads-parity-tests PROPERTIES OUTPUT_NAME "tlc-loads-parity-tests")
target_compile_definitions(tlc-loads-parity-tests PRIVATE TLC_GEO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/geo")
qt_add_resources(tlc-loads-parity-tests "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)

# Headless Canvas render smoke target (not built by default; used by the
# visual-proof recipe in the Windows/Linux packaging report).
qt_add_executable(tlc-loads-map-render-smoke
    tests/map_render_smoke.cpp
    src/backend.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
set_target_properties(tlc-loads-map-render-smoke PROPERTIES
    OUTPUT_NAME "tlc-loads-map-render-smoke"
    EXCLUDE_FROM_ALL TRUE
)
target_include_directories(tlc-loads-map-render-smoke PRIVATE src)
target_compile_definitions(tlc-loads-map-render-smoke PRIVATE
    TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
qt_add_resources(tlc-loads-map-render-smoke "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)
target_link_libraries(tlc-loads-map-render-smoke PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
)

# Non-default A5 interaction render proof (table/cards/map states).
qt_add_executable(tlc-loads-a5-render-smoke
    tests/a5_render_smoke.cpp
    src/backend.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
set_target_properties(tlc-loads-a5-render-smoke PROPERTIES
    OUTPUT_NAME "tlc-loads-a5-render-smoke"
    EXCLUDE_FROM_ALL TRUE
)
target_include_directories(tlc-loads-a5-render-smoke PRIVATE src)
target_compile_definitions(tlc-loads-a5-render-smoke PRIVATE
    TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
qt_add_resources(tlc-loads-a5-render-smoke "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)
target_link_libraries(tlc-loads-a5-render-smoke PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

# Non-default, read-only live probe for the compiled Backend network path.
qt_add_executable(tlc-loads-live-probe
    tests/live_probe.cpp
    src/backend.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
set_target_properties(tlc-loads-live-probe PROPERTIES
    OUTPUT_NAME "tlc-loads-live-probe"
    EXCLUDE_FROM_ALL TRUE
)
target_include_directories(tlc-loads-live-probe PRIVATE src)
target_link_libraries(tlc-loads-live-probe PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
)


# Brief 325 offscreen screenshot harness (real Main.qml render with local fixture cache).
qt_add_executable(tlc-loads-map-screenshots
    tests/map_screenshots.cpp
    src/backend.cpp
    src/api_client.cpp
    src/challenge_server.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
set_target_properties(tlc-loads-map-screenshots PROPERTIES
    OUTPUT_NAME "tlc-loads-map-screenshots"
    EXCLUDE_FROM_ALL TRUE
)
target_include_directories(tlc-loads-map-screenshots PRIVATE src)
target_compile_definitions(tlc-loads-map-screenshots PRIVATE
    TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
qt_add_resources(tlc-loads-map-screenshots "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)
target_link_libraries(tlc-loads-map-screenshots PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

# LX-1 pure A6/A8/A9 contract tests (no network, no Backend instance).
qt_add_executable(tlc-loads-lx1-tests
    tests/test_lx1.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    src/backhaul.cpp
    src/load_filters.cpp
    src/geo.cpp
)
target_include_directories(tlc-loads-lx1-tests PRIVATE src)
set_target_properties(tlc-loads-lx1-tests PROPERTIES OUTPUT_NAME "tlc-loads-lx1-tests")
target_compile_definitions(tlc-loads-lx1-tests PRIVATE TLC_GEO_DIR="${CMAKE_CURRENT_SOURCE_DIR}/geo")
qt_add_resources(tlc-loads-lx1-tests "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)
target_link_libraries(tlc-loads-lx1-tests PRIVATE
    Qt6::Core
    Qt6::Test
)

# Brief 326 offline write + challenge test suite (loopback only, 0 live POSTs).
qt_add_executable(tlc-loads-write-tests
    tests/test_write_client.cpp
    src/api_client.cpp
    src/challenge_server.cpp
)
target_include_directories(tlc-loads-write-tests PRIVATE src)
set_target_properties(tlc-loads-write-tests PROPERTIES OUTPUT_NAME "tlc-loads-write-tests")
target_compile_definitions(tlc-loads-write-tests PRIVATE TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(tlc-loads-write-tests PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Test
)

# Brief 326 offscreen write-dialog screenshot harness (1440x920 local fixture).
qt_add_executable(tlc-loads-write-screenshots
    tests/write_screenshots.cpp
    src/backend.cpp
    src/api_client.cpp
    src/challenge_server.cpp
    src/theme.cpp
    src/load_share.cpp
    src/saved_store.cpp
    src/backhaul.cpp
    src/cost_model.cpp
    src/contact_intent.cpp
    ${TLC_STORAGE_SOURCE}
    src/route.cpp
    src/safer_lookup.cpp
    src/approved_links.cpp
    src/load_filters.cpp
    src/geo.cpp
)
set_target_properties(tlc-loads-write-screenshots PROPERTIES
    OUTPUT_NAME "tlc-loads-write-screenshots"
    EXCLUDE_FROM_ALL TRUE
)
target_include_directories(tlc-loads-write-screenshots PRIVATE src)
target_compile_definitions(tlc-loads-write-screenshots PRIVATE
    TLC_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
)
qt_add_resources(tlc-loads-write-screenshots "geo"
    PREFIX "/geo"
    BASE geo
    FILES
        geo/cities.json
        geo/state-geom.json
        geo/NOTICE-GEO.txt
)
target_link_libraries(tlc-loads-write-screenshots PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Network
    Qt6::Qml
    Qt6::Quick
    Qt6::QuickControls2
)

enable_testing()
add_test(NAME tlc-loads-writes COMMAND tlc-loads-write-tests)
add_test(NAME tlc-loads-core COMMAND tlc-loads-tests)
add_test(NAME tlc-loads-parity COMMAND tlc-loads-parity-tests)
add_test(NAME tlc-loads-lx1 COMMAND tlc-loads-lx1-tests)
if(Python3_Interpreter_FOUND)
    add_test(NAME tlc-loads-win-path-guard
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_windows_path_guard.py
            ${CMAKE_CURRENT_SOURCE_DIR}/packaging/windows/build-windows.ps1)
    add_test(NAME tlc-loads-qml-duplicates
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qml_duplicates.py
            ${CMAKE_CURRENT_SOURCE_DIR}/src)
    add_test(NAME tlc-loads-qml-duplicate-self-test
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_qml_duplicates.py --self-test)
    add_test(NAME tlc-loads-lx1-outbound
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_lx1_outbound.py)
    add_test(NAME tlc-loads-write-guard
        COMMAND ${Python3_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_write_guard.py)
endif()
if(NODE_EXECUTABLE)
    add_test(NAME tlc-loads-map-zoom
        COMMAND ${NODE_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_map_zoom.js
            ${CMAKE_CURRENT_SOURCE_DIR}/src/components/map_zoom.js)
    add_test(NAME tlc-loads-map-clusters
        COMMAND ${NODE_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_map_clusters.js
            ${CMAKE_CURRENT_SOURCE_DIR}/src/components/map_clusters.js)
    add_test(NAME tlc-loads-map-parity
        COMMAND ${NODE_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_map_parity.js
            ${CMAKE_CURRENT_SOURCE_DIR}/src/components/map_zoom.js
            ${CMAKE_CURRENT_SOURCE_DIR}/src/components/map_clusters.js
            ${CMAKE_CURRENT_SOURCE_DIR}/src/components/map_highlight.js)
endif()

if(WIN32)
    enable_language(RC)
    set_target_properties(tlc-loads PROPERTIES WIN32_EXECUTABLE TRUE)
    target_sources(tlc-loads PRIVATE packaging/windows/tlc-loads.rc)
    target_include_directories(tlc-loads PRIVATE packaging/windows)
    install(TARGETS tlc-loads RUNTIME DESTINATION .)
endif()
