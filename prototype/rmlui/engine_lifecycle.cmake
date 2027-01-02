# The original simulation, shared by the tests and by the game itself. Only
# io_data_root.cpp decides where files go, so it is the one source built twice:
# with the temp-root guard for tests, with the player's folder for the game.
find_package(OpenAL REQUIRED)
add_subdirectory("../../3rdparty/exprtk" "engine-deps/exprtk")
add_subdirectory("../../3rdparty/fastnoise" "engine-deps/fastnoise")

file(GLOB_RECURSE lifecycle_engine_sources CONFIGURE_DEPENDS
    "../../src/base/*.cpp" "../../src/base/*.h"
    "../../src/game/*.cpp" "../../src/game/*.h"
    "../../src/gfx/*.cpp" "../../src/gfx/*.h")
# Crash reporting belongs to the desktop entry point and requires its SDK.
list(FILTER lifecycle_engine_sources EXCLUDE REGEX "/crashhandler\\.(cpp|h)$")
list(FILTER lifecycle_engine_sources EXCLUDE REGEX "/io_data_root\\.cpp$")
file(GLOB lifecycle_aggregator_sources CONFIGURE_DEPENDS
    "../../src/gui/aggregator*.cpp" "../../src/gui/aggregator*.h")
add_library(knomira_engine_core STATIC
    ${lifecycle_engine_sources} ${lifecycle_aggregator_sources}
    ../../src/gui/eventconnector.cpp ../../src/gui/eventconnector.h
    ../../src/gui/strings.cpp ../../src/gui/strings.h
    ../../src/gui/openalwrapper.cpp ../../src/gui/openalwrapper.h)
set_target_properties(knomira_engine_core PROPERTIES
    CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON AUTOMOC ON)
# Original sources assume common Qt headers. This contains no legacy game PCH,
# Noesis headers, replacement simulation objects, or stub aggregators.
target_precompile_headers(knomira_engine_core PRIVATE <QtCore> <QWidget>)
target_include_directories(knomira_engine_core PRIVATE ../../3rdparty/glad/include)
target_link_libraries(knomira_engine_core PUBLIC
    Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql
    PRIVATE OpenAL::OpenAL fastnoise exprtk)
if(MSVC)
    target_compile_options(knomira_engine_core PRIVATE /bigobj)
endif()


# Tests link knomira_lifecycle_engine and can never reach a player's saves.
add_library(knomira_test_data_root OBJECT ../../src/base/io_data_root.cpp)
target_compile_definitions(knomira_test_data_root PRIVATE KNOMIRA_ISOLATED_TEST_DATA_ROOT=1)
add_library(knomira_lifecycle_engine INTERFACE)
target_compile_definitions(knomira_lifecycle_engine INTERFACE KNOMIRA_ISOLATED_TEST_DATA_ROOT=1)
target_sources(knomira_lifecycle_engine INTERFACE $<TARGET_OBJECTS:knomira_test_data_root>)
target_link_libraries(knomira_lifecycle_engine INTERFACE knomira_engine_core)

# The game links knomira_player_engine, which keeps saves in My Games/Knomira.
add_library(knomira_player_data_root OBJECT ../../src/base/io_data_root.cpp)
target_compile_definitions(knomira_player_data_root PRIVATE KNOMIRA_PLAYER=1)
add_library(knomira_player_engine INTERFACE)
target_compile_definitions(knomira_player_engine INTERFACE KNOMIRA_PLAYER=1)
target_sources(knomira_player_engine INTERFACE $<TARGET_OBJECTS:knomira_player_data_root>)
target_link_libraries(knomira_player_engine INTERFACE knomira_engine_core)
foreach(root_target IN ITEMS knomira_test_data_root knomira_player_data_root)
    set_target_properties(${root_target} PROPERTIES CXX_STANDARD 23 CXX_STANDARD_REQUIRED ON)
    target_link_libraries(${root_target} PRIVATE Qt6::Core Qt6::Gui Qt6::Xml Qt6::Widgets Qt6::Sql)
endforeach()

add_executable(knomira_engine_lifecycle_test engine_lifecycle_test.cpp)
target_link_libraries(knomira_engine_lifecycle_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_engine_lifecycle_test PROPERTIES CXX_STANDARD 23)
add_custom_command(TARGET knomira_engine_lifecycle_test POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:knomira_engine_lifecycle_test>/content/db"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_CURRENT_SOURCE_DIR}/../../content/db/ingnomia.db.sql"
        "$<TARGET_FILE_DIR:knomira_engine_lifecycle_test>/content/db/ingnomia.db.sql"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/../../content/JSON"
        "$<TARGET_FILE_DIR:knomira_engine_lifecycle_test>/content/JSON"
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_CURRENT_SOURCE_DIR}/../../content/ai"
        "$<TARGET_FILE_DIR:knomira_engine_lifecycle_test>/content/ai"
    VERBATIM)

# PLAY-01E is an asset-dependent follow-up, reusing the same guarded original
# engine. Assets remain external and are never committed or uploaded by this target.
add_executable(knomira_colony_lifecycle_test colony_lifecycle_test.cpp)
target_link_libraries(knomira_colony_lifecycle_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_colony_lifecycle_test PROPERTIES CXX_STANDARD 23)
# The startup target stages the shared original DB/JSON/AI beside both binaries.
add_dependencies(knomira_colony_lifecycle_test knomira_engine_lifecycle_test)

# Long-running, opt-in calendar regression. Uses only the isolated engine.
add_executable(knomira_seasonal_survival_test seasonal_survival_test.cpp)
target_link_libraries(knomira_seasonal_survival_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_seasonal_survival_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_seasonal_survival_test knomira_engine_lifecycle_test)

add_executable(knomira_food_production_test food_production_test.cpp)
target_link_libraries(knomira_food_production_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_food_production_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_food_production_test knomira_engine_lifecycle_test)

add_executable(knomira_food_year_test food_year_test.cpp)
target_link_libraries(knomira_food_year_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_food_year_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_food_year_test knomira_engine_lifecycle_test)

add_executable(knomira_brewing_test brewing_test.cpp)
target_link_libraries(knomira_brewing_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_brewing_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_brewing_test knomira_engine_lifecycle_test)

add_executable(knomira_item_limits_test item_limits_test.cpp)
target_link_libraries(knomira_item_limits_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_item_limits_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_item_limits_test knomira_engine_lifecycle_test)
add_executable(knomira_build_menu_test build_menu_test.cpp)
target_link_libraries(knomira_build_menu_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_build_menu_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_build_menu_test knomira_engine_lifecycle_test)
add_executable(knomira_combat_damage_test combat_damage_test.cpp)
target_link_libraries(knomira_combat_damage_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_combat_damage_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_combat_damage_test knomira_engine_lifecycle_test)
add_executable(knomira_squad_raid_test squad_raid_test.cpp)
target_link_libraries(knomira_squad_raid_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_squad_raid_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_squad_raid_test knomira_engine_lifecycle_test)
# Not a test. Times large fights, see the top of the file.
add_executable(knomira_combat_bench combat_bench.cpp)
target_link_libraries(knomira_combat_bench PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_combat_bench PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_combat_bench knomira_engine_lifecycle_test)

add_executable(knomira_shelter_test shelter_test.cpp)
target_link_libraries(knomira_shelter_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_shelter_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_shelter_test knomira_engine_lifecycle_test)

add_executable(knomira_claim_index_test claim_index_test.cpp)
target_link_libraries(knomira_claim_index_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_claim_index_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_claim_index_test knomira_engine_lifecycle_test)
add_executable(knomira_path_test path_test.cpp)
target_link_libraries(knomira_path_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_path_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_path_test knomira_engine_lifecycle_test)
add_executable(knomira_haul_test haul_test.cpp)
target_link_libraries(knomira_haul_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_haul_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_haul_test knomira_engine_lifecycle_test)
add_executable(knomira_trips_test trips_test.cpp)
target_link_libraries(knomira_trips_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_trips_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_trips_test knomira_engine_lifecycle_test)
add_executable(knomira_mine_test mine_test.cpp)
target_link_libraries(knomira_mine_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_mine_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_mine_test knomira_engine_lifecycle_test)
add_executable(knomira_grow_test grow_test.cpp)
target_link_libraries(knomira_grow_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_grow_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_grow_test knomira_engine_lifecycle_test)
add_executable(knomira_resource_test resource_test.cpp)
target_link_libraries(knomira_resource_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_resource_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_resource_test knomira_engine_lifecycle_test)
add_executable(knomira_trade_test trade_test.cpp)
target_link_libraries(knomira_trade_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_trade_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_trade_test knomira_engine_lifecycle_test)
add_executable(knomira_families_test families_test.cpp)
target_link_libraries(knomira_families_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_families_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_families_test knomira_engine_lifecycle_test)
add_executable(knomira_stories_test stories_test.cpp)
target_link_libraries(knomira_stories_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_stories_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_stories_test knomira_engine_lifecycle_test)
add_executable(knomira_medicine_test medicine_test.cpp)
target_link_libraries(knomira_medicine_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_medicine_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_medicine_test knomira_engine_lifecycle_test)
add_executable(knomira_farm_manager_test farm_manager_test.cpp)
target_link_libraries(knomira_farm_manager_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_farm_manager_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_farm_manager_test knomira_engine_lifecycle_test)

add_executable(knomira_work_priorities_test work_priorities_test.cpp)
target_link_libraries(knomira_work_priorities_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_work_priorities_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_work_priorities_test knomira_engine_lifecycle_test)

add_executable(knomira_harvest_test harvest_test.cpp)
target_link_libraries(knomira_harvest_test PRIVATE knomira_lifecycle_engine)
set_target_properties(knomira_harvest_test PROPERTIES CXX_STANDARD 23)
add_dependencies(knomira_harvest_test knomira_engine_lifecycle_test)
