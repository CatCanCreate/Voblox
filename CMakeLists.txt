cmake_minimum_required(VERSION 3.20)
project(Voblox C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(CTest)
if(BUILD_TESTING)
    add_executable(document_tests tests/document.cpp)
    target_include_directories(document_tests PRIVATE src)
    target_compile_options(document_tests PRIVATE /utf-8)
    add_test(NAME document COMMAND document_tests)
endif()

set(IMGUI_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/imgui)
set(LUAU_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/luau)
set(LUAU_SRC
    ${LUAU_DIR}/src/Luau/Allocator.cpp ${LUAU_DIR}/src/Luau/Ast.cpp ${LUAU_DIR}/src/Luau/BuiltinFolding.cpp
    ${LUAU_DIR}/src/Luau/Builtins.cpp ${LUAU_DIR}/src/Luau/BytecodeBuilder.cpp ${LUAU_DIR}/src/Luau/BytecodeWire.cpp
    ${LUAU_DIR}/src/Luau/Compiler.cpp ${LUAU_DIR}/src/Luau/Confusables.cpp ${LUAU_DIR}/src/Luau/ConstantFolding.cpp
    ${LUAU_DIR}/src/Luau/CostModel.cpp ${LUAU_DIR}/src/Luau/Cst.cpp ${LUAU_DIR}/src/Luau/Lexer.cpp
    ${LUAU_DIR}/src/Luau/Location.cpp ${LUAU_DIR}/src/Luau/Parser.cpp ${LUAU_DIR}/src/Luau/StringUtils.cpp
    ${LUAU_DIR}/src/Luau/TableShape.cpp ${LUAU_DIR}/src/Luau/TimeTrace.cpp ${LUAU_DIR}/src/Luau/Types.cpp
    ${LUAU_DIR}/src/Luau/ValueTracking.cpp ${LUAU_DIR}/src/Luau/lcode.cpp
)
set(BLAKE3_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/blake3)
set(BLAKE3_SRC
    ${BLAKE3_DIR}/blake3.c ${BLAKE3_DIR}/blake3_dispatch.c ${BLAKE3_DIR}/blake3_portable.c
)
add_executable(Voblox
    src/main.cpp src/compiler.cpp src/memory.cpp src/launcher.cpp
    src/signer.cpp src/solver.cpp src/bits.cpp ${BLAKE3_SRC} ${LUAU_SRC}
    ${IMGUI_DIR}/imgui.cpp ${IMGUI_DIR}/imgui_draw.cpp ${IMGUI_DIR}/imgui_tables.cpp ${IMGUI_DIR}/imgui_widgets.cpp
    ${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp ${IMGUI_DIR}/backends/imgui_impl_win32.cpp ${IMGUI_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(Voblox PRIVATE src ${IMGUI_DIR} ${IMGUI_DIR}/backends ${IMGUI_DIR}/misc/cpp ${LUAU_DIR}/include ${BLAKE3_DIR})
target_compile_definitions(Voblox PRIVATE WIN32 _CRT_SECURE_NO_WARNINGS NOMINMAX UNICODE _UNICODE BLAKE3_NO_SSE2 BLAKE3_NO_SSE41 BLAKE3_NO_AVX2 BLAKE3_NO_AVX512)
target_compile_options(Voblox PRIVATE /utf-8 /MP)
target_link_libraries(Voblox PRIVATE d3d11 dxgi user32 gdi32 shell32 psapi comdlg32)
set_target_properties(Voblox PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}" RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_SOURCE_DIR}")
