cmake_minimum_required(VERSION 3.25)

if(NOT IS_ABSOLUTE "${PIXIE_SDK_ROOT}" OR NOT EXISTS "${PIXIE_SDK_ROOT}/sdk.json")
    message(FATAL_ERROR "Select an installed PixieEngine SDK with PIXIE_SDK_ROOT.")
endif()
project(LogicSandbox LANGUAGES C CXX)
set(PIXIE_ENGINE_MODE PACKAGE)
include("${PIXIE_SDK_ROOT}/cmake/PixieProject.cmake")

add_subdirectory(circuit)

file(GLOB circuit_sprites RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/*.png")
file(GLOB catalog_files RELATIVE "${CMAKE_CURRENT_SOURCE_DIR}" CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/starter/chips/*.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/starter/circuits/*.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/starter/bundles/*.json")

pixie_game(LogicSandbox SOURCES
    src/Catalog.cpp
    src/Cpu8Assembler.cpp
    src/Cpu8Rom.cpp
    src/EditHistory.cpp
    src/LessonPanel.cpp
    src/PieceMenu.cpp
    src/LoadBrowser.cpp
    src/LogicSandboxProject.cpp
    src/Panel.cpp
    src/Practice.cpp
    src/ProgramEditor.cpp
    src/Sandbox.cpp
    src/Telemetry.cpp
    ASSETS ${circuit_sprites} assets/inter-regular.ttf assets/inter-license.txt ${catalog_files}
)
target_link_libraries(LogicSandbox-game PRIVATE LogicSandbox::Circuit)

function(logic_configure_tool target)
    pixie_target_defaults(${target})
    pixie_stage_runtime(${target})
    set_target_properties(${target} PROPERTIES FOLDER game)
endfunction()

# The game's own tests: its rules, and its gestures driven with synthetic input, without a window.
# ctest --test-dir build -C Debug runs them.
enable_testing()
add_executable(logic-tests
    tests/TestMain.cpp
    tests/CalculatorTests.cpp
    tests/CodecTests.cpp
    tests/MemoryTests.cpp
    tests/DeviceTests.cpp
    tests/GestureTests.cpp
    tests/LibraryTests.cpp
    tests/LoadBrowserTests.cpp
    tests/StarterKitTests.cpp
    tests/ChipAuthoringTests.cpp
    tests/LogicTests.cpp
    tests/PanelTests.cpp
    tests/PolishTests.cpp
    tests/AdderTests.cpp
    tests/SaveTests.cpp
    tests/SignalSchedulingTests.cpp
    tests/TelemetryTests.cpp
    tests/CircuitBoardTests.cpp
    tests/TemplateTests.cpp
    tests/ToolbarTests.cpp
    tests/EditingTests.cpp
    tests/JunctionTests.cpp
    tests/WiringTests.cpp
    tests/CatalogTests.cpp
    tests/ComponentTests.cpp
    tests/ProcessorTests.cpp
    tests/Cpu8Tests.cpp
)
target_include_directories(logic-tests PRIVATE tests)
target_link_libraries(logic-tests PRIVATE LogicSandbox-game LogicSandbox::Circuit logic-json)
logic_configure_tool(logic-tests)
add_test(NAME logic-tests COMMAND logic-tests)

# A consumer links only the circuit library and uses its public header.
add_executable(logic-circuit-tests tests/CircuitRuntimeTests.cpp)
target_link_libraries(logic-circuit-tests PRIVATE LogicSandbox::Circuit)
logic_configure_tool(logic-circuit-tests)
add_test(NAME logic-circuit-tests COMMAND logic-circuit-tests
    "${CMAKE_CURRENT_SOURCE_DIR}/starter/chips/half adder.json"
    "${CMAKE_CURRENT_SOURCE_DIR}/starter/chips/full adder.json")

# logic-shot: a picture of the project at a chosen zoom and center, rendered in a hidden window, to
# look at the game without anyone at the computer (see tools/Shot.cpp).
add_executable(logic-shot tools/Shot.cpp)
target_link_libraries(logic-shot PRIVATE LogicSandbox-game)
logic_configure_tool(logic-shot)

# Reproducible, isolated chip construction and telemetry checkpoints.
add_executable(logic-progress tools/Progression.cpp)
target_include_directories(logic-progress PRIVATE tests)
target_link_libraries(logic-progress PRIVATE LogicSandbox-game logic-json)
logic_configure_tool(logic-progress)

add_executable(logic-board tools/Board.cpp)
target_include_directories(logic-board PRIVATE tests)
target_link_libraries(logic-board PRIVATE LogicSandbox-game logic-json)
logic_configure_tool(logic-board)

add_executable(logic-modular tools/Modular.cpp)
target_include_directories(logic-modular PRIVATE tests)
target_link_libraries(logic-modular PRIVATE LogicSandbox-game logic-json)
logic_configure_tool(logic-modular)

# Offline authoring only. Players use the finished circuits in starter/.
add_executable(logic-lessons EXCLUDE_FROM_ALL tools/Lessons.cpp)
target_include_directories(logic-lessons PRIVATE tests)
target_link_libraries(logic-lessons PRIVATE LogicSandbox-game logic-json)
logic_configure_tool(logic-lessons)

add_executable(logic-cpu8 EXCLUDE_FROM_ALL tools/Cpu8Bundle.cpp)
target_include_directories(logic-cpu8 PRIVATE tests)
target_link_libraries(logic-cpu8 PRIVATE LogicSandbox-game logic-json)
logic_configure_tool(logic-cpu8)
