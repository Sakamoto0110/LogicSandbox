if(NOT TARGET Pixie::Runtime)
    message(FATAL_ERROR "Configure the PixieEngine SDK before adding the LogicSandbox circuit library.")
endif()

set(logic_root "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(logic_generated "${CMAKE_CURRENT_BINARY_DIR}/generated")

add_library(logic-json INTERFACE)
target_include_directories(logic-json SYSTEM INTERFACE "${logic_root}/third-party")

# Embed the assets used by the circuit implementation. MSVC limits each string literal's size.
function(logic_embed_text source output)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${source}")
    file(READ "${source}" content)
    string(LENGTH "${content}" content_size)
    set(literals "")
    set(offset 0)
    while(offset LESS content_size)
        string(SUBSTRING "${content}" ${offset} 4000 chunk)
        string(APPEND literals "    R\"circuit(${chunk})circuit\"\n")
        math(EXPR offset "${offset} + 4000")
    endwhile()
    set(${output} "${literals}" PARENT_SCOPE)
endfunction()

logic_embed_text("${logic_root}/assets/gates.json" gate_shapes)
file(CONFIGURE OUTPUT "${logic_generated}/GatesJson.hpp" CONTENT
"#pragma once

inline constexpr const char* kGatesJson =
@gate_shapes@;
" @ONLY)

logic_embed_text("${logic_root}/starter/chips/half adder.json" half_adder)
logic_embed_text("${logic_root}/starter/chips/full adder.json" full_adder)
file(CONFIGURE OUTPUT "${logic_generated}/StarterCircuits.hpp" CONTENT
"#pragma once
#include <string_view>

inline constexpr std::string_view kStarter_half =
@half_adder@;
inline constexpr std::string_view kStarter_full =
@full_adder@;
" @ONLY)

add_library(logic-circuit STATIC
    Circuit.cpp
    CircuitWorld.cpp
    "${logic_root}/src/Chips.cpp"
    "${logic_root}/src/CircuitBoard.cpp"
    "${logic_root}/src/GateShapes.cpp"
    "${logic_root}/src/Library.cpp"
    "${logic_root}/src/Pieces.cpp"
    "${logic_root}/src/Saves.cpp"
    "${logic_root}/src/Signals.cpp"
    "${logic_root}/src/Wires.cpp"
)
add_library(LogicSandbox::Circuit ALIAS logic-circuit)
target_compile_features(logic-circuit PUBLIC cxx_std_20)
target_include_directories(logic-circuit PUBLIC include PRIVATE "${logic_root}/src" "${logic_generated}")
target_link_libraries(logic-circuit PRIVATE Pixie::Runtime logic-json)
pixie_target_defaults(logic-circuit)
set_target_properties(logic-circuit PROPERTIES POSITION_INDEPENDENT_CODE ON)
