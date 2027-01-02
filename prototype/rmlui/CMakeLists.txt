cmake_minimum_required(VERSION 3.25) # FindOpenAL's imported target.
project(KnomiraRmlUiPrototype VERSION 0.1 LANGUAGES CXX)

# Standalone experiment: no dependency on the game's Noesis-based CMake.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
include(FetchContent)

set(RMLUI_SAMPLES OFF CACHE BOOL "" FORCE)
set(RMLUI_SHELL ON CACHE BOOL "Enable upstream example backends" FORCE)
set(RMLUI_BACKEND GLFW_GL3 CACHE STRING "" FORCE)
set(RMLUI_FONT_ENGINE freetype CACHE STRING "" FORCE)
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Static RmlUi prototype" FORCE)

find_package(Freetype REQUIRED)
find_package(glfw3 CONFIG REQUIRED)

FetchContent_Declare(rmlui
    GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
    GIT_TAG 6.3
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(rmlui)

add_executable(knomira_rmlui_prototype main.cpp)
target_link_libraries(knomira_rmlui_prototype PRIVATE
    RmlUi::RmlUi
    rmlui_backend_GLFW_GL3
)
# Copy the RML document to the runtime output directory for both CI and local builds.
add_custom_command(TARGET knomira_rmlui_prototype POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/main_menu.rml"
        "$<TARGET_FILE_DIR:knomira_rmlui_prototype>/main_menu.rml"
    VERBATIM
)
if(MSVC)
    target_compile_options(knomira_rmlui_prototype PRIVATE /W4)
else()
    target_compile_options(knomira_rmlui_prototype PRIVATE -Wall -Wextra)
endif()

# Opt-in next-stage test: host RmlUi in a real Qt QWindow/QOpenGLContext.
# This verifies the game's windowing approach without altering the game.
option(KNOMIRA_BUILD_QT_HOST "Build Qt-hosted RmlUi integration proof of concept" OFF)
if(KNOMIRA_BUILD_QT_HOST)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui)
    add_executable(knomira_rmlui_qt_host
        qt_host.cpp
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
    )
    target_include_directories(knomira_rmlui_qt_host PRIVATE
        "${rmlui_SOURCE_DIR}/Backends"
    )
    target_link_libraries(knomira_rmlui_qt_host PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui
    )
    # XInput loads dynamically from Windows; no SDK import-library link needed.
    add_custom_command(TARGET knomira_rmlui_qt_host POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/main_menu.rml"
            "$<TARGET_FILE_DIR:knomira_rmlui_qt_host>/main_menu.rml"
        VERBATIM
    )
    if(MSVC)
        target_compile_options(knomira_rmlui_qt_host PRIVATE /W4)
    endif()

    # Compile the exact adapter used by the real MainWindow integration,
    # even without the proprietary NoesisSDK. Keep this as a compile-only
    # static library to catch Qt/RmlUi/GLAD header errors on Windows CI.
    add_library(knomira_rmlui_engine_adapter_compile STATIC
        engine_overlay.cpp
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
    )
    target_include_directories(knomira_rmlui_engine_adapter_compile PRIVATE
        "${rmlui_SOURCE_DIR}/Backends"
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include"
    )
    target_compile_definitions(knomira_rmlui_engine_adapter_compile PRIVATE
        "RMLUI_GL3_CUSTOM_LOADER=<glad/gl.h>"
    )
    target_link_libraries(knomira_rmlui_engine_adapter_compile PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui
    )
endif()

# Noesis-free executable: Qt + RmlUi + original save metadata discovery.
# A separate executable to protect the verified Qt/Xbox prototype.
option(KNOMIRA_BUILD_GAME_SHELL "Build the next Noesis-free game shell milestone" OFF)
if(KNOMIRA_BUILD_GAME_SHELL)
    find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Xml)
    add_executable(knomira_game_shell
        qt_host.cpp
        save_catalog.cpp
        save_catalog.h
        input_bindings.cpp
        input_bindings.h
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
    )
    target_compile_definitions(knomira_game_shell PRIVATE KNOMIRA_GAME_SHELL=1)
    target_include_directories(knomira_game_shell PRIVATE
        "${rmlui_SOURCE_DIR}/Backends"
    )
    target_link_libraries(knomira_game_shell PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui
    )
    add_custom_command(TARGET knomira_game_shell POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/game_shell.rml"
            "$<TARGET_FILE_DIR:knomira_game_shell>/game_shell.rml"
        # The original DB::init expects <appDir>/content/db/ingnomia.db.sql.
        # Stage only the original read-only database asset at this milestone.
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:knomira_game_shell>/content/db"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/db/ingnomia.db.sql"
            "$<TARGET_FILE_DIR:knomira_game_shell>/content/db/ingnomia.db.sql"
        # The original Global::loadBehaviorTrees consumes content/ai;
        # NewGameSettings falls back to content/JSON/newgame.json.
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/ai"
            "$<TARGET_FILE_DIR:knomira_game_shell>/content/ai"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/JSON"
            "$<TARGET_FILE_DIR:knomira_game_shell>/content/JSON"
        VERBATIM
    )
    if(MSVC)
        target_compile_options(knomira_game_shell PRIVATE /W4)
    endif()
    add_executable(knomira_save_catalog_test
        save_catalog_test.cpp
        save_catalog.cpp
        save_catalog.h
    )
    target_link_libraries(knomira_save_catalog_test PRIVATE Qt6::Core)
    add_executable(knomira_session_archive_test session_archive_test.cpp session_archive.h)
    target_link_libraries(knomira_session_archive_test PRIVATE Qt6::Core)

    add_executable(knomira_input_bindings_test
        input_bindings_test.cpp
        input_bindings.cpp
        input_bindings.h
    )
    target_link_libraries(knomira_input_bindings_test PRIVATE Qt6::Core Qt6::Gui)
    add_executable(knomira_world_probe_actions_test world_probe_actions_test.cpp)
    target_link_libraries(knomira_world_probe_actions_test PRIVATE Qt6::Core)

    add_executable(knomira_colony_needs_test colony_needs_test.cpp)
    add_executable(knomira_overworld_test overworld_test.cpp ../../src/game/overworld.cpp ../../src/game/traits.cpp ../../src/game/peoples.cpp ../../src/game/legendkinds.cpp)
    target_link_libraries(knomira_overworld_test PRIVATE Qt6::Core)
    set_target_properties(knomira_overworld_test PROPERTIES CXX_STANDARD 23)

    # UI geometry regression test: uses the real RmlUi layout engine and
    # a no-op renderer, so it runs in CI without a window or OpenGL context.
    add_executable(knomira_rmlui_layout_test controls_layout_test.cpp)
    target_link_libraries(knomira_rmlui_layout_test PRIVATE RmlUi::RmlUi)

    # The game's world renderer header must not drag in NoesisGUI transitively.
    # Compile-only test: the actual engine implementation is not linked here.
    add_library(knomira_world_renderer_header_compile OBJECT
        world_renderer_header_compile.cpp
    )
    target_include_directories(knomira_world_renderer_header_compile PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include"
    )
    target_link_libraries(knomira_world_renderer_header_compile PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml
    )

    # First real C++ simulation-source compile gate. Unlike the existing
    # public-header test, this compiles selected original engine .cpp files
    # independently from Noesis and the legacy game's forced PCH. This does
    # not link GameManager or run a colony yet.
    find_package(Qt6 6.4 REQUIRED COMPONENTS Widgets Sql)
    # The real renderer's checked-in GLAD implementation is C, not C++.
    # Enable C only for this opt-in game-shell test configuration.
    enable_language(C)
    add_library(knomira_simulation_source_compile OBJECT
        "../../src/game/game.cpp"
        "../../src/base/config.cpp"
        "../../src/base/config_persistence.cpp"
        "../../src/base/db.cpp"
        "../../src/base/gamestate.cpp"
        "../../src/base/global.cpp"
        "../../src/base/io.cpp"
        "../../src/base/io_data_root.cpp"
        "../../src/base/io_settings_file.cpp"
        "../../src/base/io_json_writer.cpp"
        "../../src/game/gamemanager.cpp"
        "../../src/gui/strings.cpp"
        "../../src/game/newgamesettings.cpp"
        "../../src/game/techtree.cpp"
        "../../src/base/pathfinder.cpp"
        "../../src/gui/eventconnector.cpp"
    )
    # The original game's executable compiles its sources as C++23.
    # Compile the real Qt signal/slot meta-object code alongside the game's
    # sources; otherwise a compile-only gate can conceal moc errors until link.
    set_target_properties(knomira_simulation_source_compile PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON AUTOMOC ON
    )
    # This is a compile-only integration/test target, never the shipping game.
    # Ensure any future smoke executable reusing these objects cannot silently
    # create files in Documents/My Games/Ingnomia.
    target_compile_definitions(knomira_simulation_source_compile PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1
    )
    target_include_directories(knomira_simulation_source_compile PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include"
    )
    target_link_libraries(knomira_simulation_source_compile PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql
    )

    # A linkable, read-only game-data bootstrap test. Executes the actual
    # game's SQL asset in SQLite :memory:, checking the tables needed for
    # gameplay initialization without creating config files or save folders.
    add_executable(knomira_engine_db_bootstrap_test
        engine_database_smoke.cpp
    )
    target_link_libraries(knomira_engine_db_bootstrap_test PRIVATE
        Qt6::Core Qt6::Sql Qt6::Xml
    )

    # First linked original Config constructor test. It links only actual
    # Config/IO startup translation units and must always run with a marked
    # temporary root. Never attach this macro to shipping targets.
    add_executable(knomira_engine_config_bootstrap_test
        engine_config_bootstrap_test.cpp
        "../../src/base/config.cpp"
        "../../src/base/io_data_root.cpp"
        "../../src/base/io_settings_file.cpp"
    )
    target_compile_definitions(knomira_engine_config_bootstrap_test PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1
    )
    target_link_libraries(knomira_engine_config_bootstrap_test PRIVATE Qt6::Core)

    # Real original DB and localization bootstrap, layered on the verified
    # Config-only smoke test without duplicate IO/config source extractions.
    add_executable(knomira_engine_services_bootstrap_test
        engine_services_bootstrap_test.cpp
        "../../src/base/config.cpp"
        "../../src/base/db.cpp"
        "../../src/base/io_data_root.cpp"
        "../../src/base/io_settings_file.cpp"
        "../../src/gui/strings.cpp"
    )
    set_target_properties(knomira_engine_services_bootstrap_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON
    )
    target_compile_definitions(knomira_engine_services_bootstrap_test PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1
    )
    target_link_libraries(knomira_engine_services_bootstrap_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql
    )

    # Real NewGameSettings constructor and save/reload under the same
    # isolated data root as the original Config + DB + Strings smoke.
    add_executable(knomira_newgame_settings_bootstrap_test
        newgame_settings_bootstrap_test.cpp
        "../../src/game/newgamesettings.cpp"
        "../../src/game/newgamesettings.h"
        "../../src/base/config.cpp"
        "../../src/base/db.cpp"
        "../../src/base/io_data_root.cpp"
        "../../src/base/io_json_writer.cpp"
        "../../src/base/io_settings_file.cpp"
        "../../src/gui/strings.cpp"
    )
    set_target_properties(knomira_newgame_settings_bootstrap_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON AUTOMOC ON
    )
    target_compile_definitions(knomira_newgame_settings_bootstrap_test PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1
    )
    target_link_libraries(knomira_newgame_settings_bootstrap_test PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql
    )

    # Test the same data-folder resolver used by IO::getDataFolder, but with
    # test-only compile guard. Production keeps Documents/My Games/Ingnomia.
    add_executable(knomira_io_data_root_test
        io_data_root_test.cpp
        "../../src/base/io_data_root.cpp"
    )
    target_compile_definitions(knomira_io_data_root_test PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1
    )
    target_link_libraries(knomira_io_data_root_test PRIVATE Qt6::Core)

    # Second compilation of the same test with NO test-only macro verifies
    # the shipping default ignores KNOMIRA_TEST_DATA_ROOT.
    add_executable(knomira_io_data_root_production_test
        io_data_root_test.cpp
        "../../src/base/io_data_root.cpp"
    )
    target_link_libraries(knomira_io_data_root_production_test PRIVATE Qt6::Core)

    # Compile-only check for real game startup and command interfaces.
    # No proprietary GUI libraries or precompiled headers.
    add_library(knomira_engine_headers_compile OBJECT
        engine_headers_compile.cpp
    )
    target_link_libraries(knomira_engine_headers_compile PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml
    )

    # PLAY-01D: link and execute the actual GameManager/EventConnector tree.
    include(engine_lifecycle.cmake)

    # PLAY-01G: compile the ACTUAL original world-renderer implementation
    # without any legacy MainWindow or Noesis GUI headers. This is strictly a
    # source compile gate; it neither links the renderer into the shell nor
    # demonstrates actual OpenGL rendering, world visibility or input.
    add_library(knomira_world_renderer_source_compile OBJECT
        ../../src/gui/mainwindowrenderer.cpp
        ../../src/gui/mainwindowrenderer.h)
    set_target_properties(knomira_world_renderer_source_compile PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
    target_precompile_headers(knomira_world_renderer_source_compile PRIVATE
        <QtCore> <QWidget>)
    target_include_directories(knomira_world_renderer_source_compile PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include")
    target_compile_definitions(knomira_world_renderer_source_compile PRIVATE
        KNOMIRA_ISOLATED_TEST_DATA_ROOT=1)
    target_link_libraries(knomira_world_renderer_source_compile PRIVATE
        Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql)

    # PLAY-01F: a separate, opt-in, disposable-root UI-to-engine probe.
    # This is NOT the shipping executable. The lifecycle library exports the
    # KNOMIRA_ISOLATED_TEST_DATA_ROOT guard and uses the original game objects.
    add_executable(knomira_game_shell_engine_probe
        qt_host.cpp shell_engine_probe.cpp shell_engine_probe.h
        save_catalog.cpp save_catalog.h
        input_bindings.cpp input_bindings.h
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
    )
    target_compile_definitions(knomira_game_shell_engine_probe PRIVATE
        KNOMIRA_GAME_SHELL=1 KNOMIRA_SHELL_ENGINE_PROBE=1)
    target_include_directories(knomira_game_shell_engine_probe PRIVATE
        "${rmlui_SOURCE_DIR}/Backends")
    target_link_libraries(knomira_game_shell_engine_probe PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui Qt6::Widgets
        knomira_lifecycle_engine)
    set_target_properties(knomira_game_shell_engine_probe PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    if(MSVC)
        target_compile_options(knomira_game_shell_engine_probe PRIVATE /W4)
    endif()
    add_custom_command(TARGET knomira_game_shell_engine_probe POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/game_shell.rml"
            "$<TARGET_FILE_DIR:knomira_game_shell_engine_probe>/game_shell.rml"
        COMMAND ${CMAKE_COMMAND} -E make_directory
            "$<TARGET_FILE_DIR:knomira_game_shell_engine_probe>/content/db"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/db/ingnomia.db.sql"
            "$<TARGET_FILE_DIR:knomira_game_shell_engine_probe>/content/db/ingnomia.db.sql"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/JSON"
            "$<TARGET_FILE_DIR:knomira_game_shell_engine_probe>/content/JSON"
        COMMAND ${CMAKE_COMMAND} -E copy_directory
            "${CMAKE_CURRENT_SOURCE_DIR}/../../content/ai"
            "$<TARGET_FILE_DIR:knomira_game_shell_engine_probe>/content/ai"
        VERBATIM)

    # Asset-free startup proof: real Config/DB/GameManager/EventConnector,
    # a marked temporary root, no New Game and no player-save modification.
    add_executable(knomira_shell_engine_preflight_test
        shell_engine_preflight_test.cpp shell_engine_probe.cpp shell_engine_probe.h
        input_bindings.cpp input_bindings.h)
    target_compile_definitions(knomira_shell_engine_preflight_test PRIVATE
        KNOMIRA_SHELL_ENGINE_PROBE=1)
    target_link_libraries(knomira_shell_engine_preflight_test PRIVATE
        knomira_lifecycle_engine Qt6::Widgets)
    set_target_properties(knomira_shell_engine_preflight_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    add_dependencies(knomira_shell_engine_preflight_test
        knomira_game_shell_engine_probe)

    add_executable(knomira_world_file_layout_test world_file_layout_test.cpp)
    set_target_properties(knomira_world_file_layout_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)

    add_executable(knomira_probe_save_roundtrip_test
        probe_save_roundtrip_test.cpp shell_engine_probe.cpp shell_engine_probe.h
        save_catalog.cpp save_catalog.h)
    target_compile_definitions(knomira_probe_save_roundtrip_test PRIVATE
        KNOMIRA_SHELL_ENGINE_PROBE=1)
    target_link_libraries(knomira_probe_save_roundtrip_test PRIVATE
        knomira_lifecycle_engine Qt6::Widgets)
    set_target_properties(knomira_probe_save_roundtrip_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    # The engine probe stages the read-only DB, AI and JSON beside the test.
    add_dependencies(knomira_probe_save_roundtrip_test knomira_game_shell_engine_probe)

    # PLAY-01H-00: force a real executable link of the original renderer,
    # its AUTOMOC objects and checked-in C GLAD implementation against the
    # original isolated engine. Constructor/signal smoke only: NO GL context,
    # sprite sheets, production save access, or world generation.
    add_executable(knomira_world_renderer_link_smoke_test
        world_renderer_link_smoke_test.cpp
        shell_engine_probe.cpp shell_engine_probe.h
        $<TARGET_OBJECTS:knomira_world_renderer_source_compile>
        "../../3rdparty/glad/src/gl.c")
    target_include_directories(knomira_world_renderer_link_smoke_test PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include")
    target_link_libraries(knomira_world_renderer_link_smoke_test PRIVATE
        knomira_lifecycle_engine Qt6::Widgets)
    set_target_properties(knomira_world_renderer_link_smoke_test PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    # Existing preflight stage copies read-only DB/AI/JSON to the output path.
    add_dependencies(knomira_world_renderer_link_smoke_test
        knomira_shell_engine_preflight_test)

    # PLAY-01H-01: opt-in original colony world in the existing Qt/RmlUi
    # window. This is a compile/link proof only on CI; live GPU and authorized
    # tilesheet testing is separately required and must never use player saves.
    add_executable(knomira_game_shell_world_probe
        qt_host.cpp shell_engine_probe.cpp shell_engine_probe.h
        save_catalog.cpp save_catalog.h
        input_bindings.cpp input_bindings.h
        $<TARGET_OBJECTS:knomira_world_renderer_source_compile>
        "../../3rdparty/glad/src/gl.c"
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp")
    # Share the ORIGINAL engine's 4.3 GLAD C loader across the world and
    # RmlUi GL3 backend; never link two separate GLAD implementations into
    # the same QOpenGLContext-bound executable.
    target_compile_definitions(knomira_game_shell_world_probe PRIVATE
        KNOMIRA_GAME_SHELL=1 KNOMIRA_SHELL_ENGINE_PROBE=1
        KNOMIRA_SHELL_WORLD_RENDERER=1
        "RMLUI_GL3_CUSTOM_LOADER=<glad/gl.h>")
    target_include_directories(knomira_game_shell_world_probe PRIVATE
        "${rmlui_SOURCE_DIR}/Backends"
        "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include")
    target_link_libraries(knomira_game_shell_world_probe PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui Qt6::Widgets
        knomira_lifecycle_engine)
    if(MSVC)
        target_compile_options(knomira_game_shell_world_probe PRIVATE /bigobj)
    endif()
    set_target_properties(knomira_game_shell_world_probe PROPERTIES
        CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    if(MSVC)
        target_compile_options(knomira_game_shell_world_probe PRIVATE /W4)
    endif()
    # The test-engine probe already stages the original read-only DB/AI/JSON
    # and the Rml document beside the executable, with no licensed tilesheets.
    add_dependencies(knomira_game_shell_world_probe
        knomira_game_shell_engine_probe)

    # The game itself. The same window and engine as the world test build, with the
    # player's own save folder, sound, and everything it reads staged beside it.
    set(knomira_game_sources
        qt_host.cpp shell_engine_probe.cpp shell_engine_probe.h
        save_catalog.cpp save_catalog.h input_bindings.cpp input_bindings.h
        $<TARGET_OBJECTS:knomira_world_renderer_source_compile>
        "../../3rdparty/glad/src/gl.c"
        "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp")
    if(WIN32)
        list(APPEND knomira_game_sources knomira.rc)
    endif()
    add_executable(Knomira WIN32 ${knomira_game_sources})
    target_compile_definitions(Knomira PRIVATE
        KNOMIRA_GAME_SHELL=1 KNOMIRA_SHELL_ENGINE_PROBE=1 KNOMIRA_SHELL_WORLD_RENDERER=1
        "RMLUI_GL3_CUSTOM_LOADER=<glad/gl.h>")
    target_include_directories(Knomira PRIVATE
        "${rmlui_SOURCE_DIR}/Backends" "${CMAKE_CURRENT_SOURCE_DIR}/../../3rdparty/glad/include")
    target_link_libraries(Knomira PRIVATE
        RmlUi::RmlUi Qt6::Core Qt6::Gui Qt6::Widgets knomira_player_engine)
    set_target_properties(Knomira PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/game")
    if(MSVC)
        target_compile_options(Knomira PRIVATE /W4 /bigobj)
    endif()
    set(knomira_content "${CMAKE_CURRENT_SOURCE_DIR}/../../content")
    add_custom_target(knomira_game_content ALL
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/game_shell.rml" "$<TARGET_FILE_DIR:Knomira>/game_shell.rml"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${knomira_content}/db/ingnomia.db.sql" "$<TARGET_FILE_DIR:Knomira>/content/db/ingnomia.db.sql"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${knomira_content}/JSON" "$<TARGET_FILE_DIR:Knomira>/content/JSON"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${knomira_content}/ai" "$<TARGET_FILE_DIR:Knomira>/content/ai"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${knomira_content}/shaders" "$<TARGET_FILE_DIR:Knomira>/content/shaders"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${knomira_content}/simple-tiles" "$<TARGET_FILE_DIR:Knomira>/content/simple-tiles"
        VERBATIM)
    add_dependencies(knomira_game_content Knomira)

    enable_testing()
    add_test(NAME knomira_world_renderer_link_smoke_test
        COMMAND knomira_world_renderer_link_smoke_test)
    set_tests_properties(knomira_world_renderer_link_smoke_test PROPERTIES
        TIMEOUT 60)
    foreach(smoke_target IN ITEMS
        knomira_save_catalog_test knomira_session_archive_test knomira_input_bindings_test knomira_world_probe_actions_test knomira_colony_needs_test knomira_overworld_test
        knomira_engine_config_bootstrap_test knomira_engine_services_bootstrap_test
        knomira_newgame_settings_bootstrap_test knomira_io_data_root_test
        knomira_io_data_root_production_test knomira_engine_lifecycle_test)
        add_test(NAME ${smoke_target} COMMAND ${smoke_target})
        set_tests_properties(${smoke_target} PROPERTIES TIMEOUT 60)
    endforeach()
    add_test(NAME knomira_engine_db_bootstrap_test COMMAND knomira_engine_db_bootstrap_test
        "${CMAKE_CURRENT_SOURCE_DIR}/../../content/db/ingnomia.db.sql")
    add_test(NAME knomira_rmlui_layout_test COMMAND knomira_rmlui_layout_test
        "${CMAKE_CURRENT_SOURCE_DIR}/game_shell.rml")
    add_test(NAME knomira_shell_engine_preflight_test COMMAND knomira_shell_engine_preflight_test)
    set_tests_properties(knomira_shell_engine_preflight_test PROPERTIES TIMEOUT 60)
    add_test(NAME knomira_world_file_layout_test COMMAND knomira_world_file_layout_test)
    add_test(NAME knomira_probe_save_roundtrip_test COMMAND knomira_probe_save_roundtrip_test)
    set_tests_properties(knomira_probe_save_roundtrip_test PROPERTIES
        TIMEOUT 180 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_colony_lifecycle_test COMMAND knomira_colony_lifecycle_test)
    set_tests_properties(knomira_colony_lifecycle_test PROPERTIES
        TIMEOUT 180 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_food_year_test COMMAND knomira_food_year_test)
    set_tests_properties(knomira_food_year_test PROPERTIES
        TIMEOUT 1800 SKIP_RETURN_CODE 77 LABELS "long;requires-authorized-tilesheets")
    add_test(NAME knomira_food_production_test COMMAND knomira_food_production_test)
    add_test(NAME knomira_brewing_test COMMAND knomira_brewing_test)
    add_test(NAME knomira_harvest_test COMMAND knomira_harvest_test)
    add_test(NAME knomira_build_menu_test COMMAND knomira_build_menu_test)
    set_tests_properties(knomira_build_menu_test PROPERTIES
        TIMEOUT 1800 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_item_limits_test COMMAND knomira_item_limits_test)
    set_tests_properties(knomira_item_limits_test PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_claim_index_test COMMAND knomira_claim_index_test)
    set_tests_properties(knomira_claim_index_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_path_test COMMAND knomira_path_test)
    set_tests_properties(knomira_path_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_haul_test COMMAND knomira_haul_test)
    set_tests_properties(knomira_haul_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_trips_test COMMAND knomira_trips_test)
    set_tests_properties(knomira_trips_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_mine_test COMMAND knomira_mine_test)
    set_tests_properties(knomira_mine_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_grow_test COMMAND knomira_grow_test)
    set_tests_properties(knomira_grow_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_resource_test COMMAND knomira_resource_test)
    set_tests_properties(knomira_resource_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_trade_test COMMAND knomira_trade_test)
    set_tests_properties(knomira_trade_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_families_test COMMAND knomira_families_test)
    set_tests_properties(knomira_families_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_stories_test COMMAND knomira_stories_test)
    set_tests_properties(knomira_stories_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_medicine_test COMMAND knomira_medicine_test)
    set_tests_properties(knomira_medicine_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_farm_manager_test COMMAND knomira_farm_manager_test)
    set_tests_properties(knomira_farm_manager_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_work_priorities_test COMMAND knomira_work_priorities_test)
    set_tests_properties(knomira_work_priorities_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_shelter_test COMMAND knomira_shelter_test)
    set_tests_properties(knomira_shelter_test PROPERTIES
        TIMEOUT 300 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_combat_damage_test COMMAND knomira_combat_damage_test)
    set_tests_properties(knomira_combat_damage_test PROPERTIES
        TIMEOUT 180 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_squad_raid_test COMMAND knomira_squad_raid_test)
    set_tests_properties(knomira_squad_raid_test PROPERTIES
        TIMEOUT 180 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    set_tests_properties(knomira_harvest_test PROPERTIES
        TIMEOUT 180 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    set_tests_properties(knomira_brewing_test PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    set_tests_properties(knomira_food_production_test PROPERTIES
        TIMEOUT 600 SKIP_RETURN_CODE 77 LABELS "requires-authorized-tilesheets")
    add_test(NAME knomira_seasonal_survival_test COMMAND knomira_seasonal_survival_test)
    set_tests_properties(knomira_seasonal_survival_test PROPERTIES
        TIMEOUT 1800 SKIP_RETURN_CODE 77 LABELS "long;requires-authorized-tilesheets")
endif()
