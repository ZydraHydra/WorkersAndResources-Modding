add_library(ShadowEconomy SHARED
    src/main.cpp
    src/ShadowEngine.cpp
    src/ShadowHooks.cpp
    src/ShadowUI.cpp
)

set_target_properties(ShadowEconomy PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

target_include_directories(ShadowEconomy PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(ShadowEconomy PRIVATE
    wrsr_common
    mini_lib
    shell32
)

target_compile_definitions(ShadowEconomy PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)

wrsr_configure_mod_version(ShadowEconomy "${CMAKE_CURRENT_SOURCE_DIR}")
wrsr_embed_offsets(ShadowEconomy "${CMAKE_CURRENT_SOURCE_DIR}/config/offsets.ini")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/config/offsets.ini")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/config/offsets.ini"
        "${CMAKE_CURRENT_BINARY_DIR}/offsets.ini"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ShadowEconomy.ini")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/ShadowEconomy.ini"
        "${CMAKE_CURRENT_BINARY_DIR}/ShadowEconomy.ini"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/ShadowEconomy.grml.json")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/ShadowEconomy.grml.json"
        "${CMAKE_CURRENT_BINARY_DIR}/ShadowEconomy.grml.json"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/vfs")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/vfs" DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
endif()

# ── Standalone C++20 unit tests for ShadowEngine simulation logic ─────────────
add_executable(ShadowEconomyTests
    tests/test_shadow_engine.cpp
    src/ShadowEngine.cpp
)

set_target_properties(ShadowEconomyTests PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

target_include_directories(ShadowEconomyTests PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/tests"
)

target_link_libraries(ShadowEconomyTests PRIVATE
    mini_lib
)

target_compile_definitions(ShadowEconomyTests PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)

add_test(NAME ShadowEconomyTests COMMAND ShadowEconomyTests)
