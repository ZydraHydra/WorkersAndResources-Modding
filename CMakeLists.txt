cmake_minimum_required(VERSION 3.24)
project(WorkersAndResourcesModding LANGUAGES C CXX VERSION 1.0.0)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(ModVersioning)
include(EmbedOffsets)

set(WRSR_GAME_VERSION "latest" CACHE STRING "Target WRSR game version track (e.g. 1.1.1.7, latest)")

# CMP0169: allow FetchContent_Populate for MinHook (its upstream CMakeLists targets < 3.5)
cmake_policy(SET CMP0169 OLD)

# Static CRT (/MT) across all targets so subscribers never need VCRedist DLLs
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# ── Canonical GRML Pure-C ABI Header (Mirror / Submodule / Sibling / FetchContent) ─────
set(_grml_mirror_inc    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/grml")
set(_grml_submodule_inc "${CMAKE_CURRENT_SOURCE_DIR}/third_party/grml/include")
set(_grml_sibling_inc   "${CMAKE_CURRENT_SOURCE_DIR}/../GloriousRepublicModLoader/include")
if(EXISTS "${_grml_mirror_inc}/grml_api.h")
    include_directories("${_grml_mirror_inc}")
elseif(EXISTS "${_grml_submodule_inc}/grml_api.h")
    include_directories("${_grml_submodule_inc}")
elseif(EXISTS "${_grml_sibling_inc}/grml_api.h")
    include_directories("${_grml_sibling_inc}")
else()
    include(FetchContent)
    FetchContent_Declare(
        grml_sdk
        GIT_REPOSITORY https://github.com/ZydraHydra/GloriousRepublicModLoader.git
        GIT_TAG        main
        GIT_SHALLOW    TRUE
    )
    FetchContent_Populate(grml_sdk)
    FetchContent_GetProperties(grml_sdk SOURCE_DIR grml_sdk_SOURCE_DIR)
    include_directories("${grml_sdk_SOURCE_DIR}/include")
endif()

# ── Mod toggles (add new mods here) ───────────────────────────────────────────
option(WRSR_BUILD_TRADE_PRICE_LIMITS "Build TradePriceLimits plugin" ON)
option(WRSR_BUILD_CUSTOMS_SPEED_CONTROL "Build CustomsSpeedControl plugin" ON)
option(WRSR_BUILD_SMART_DO_BATCHING "Build SmartDOBatching plugin" ON)
option(WRSR_BUILD_CO_DISPATCH_CONTROL "Build CODispatchControl plugin" ON)
option(WRSR_BUILD_TECH_SERVICE_CONTROL "Build TechServiceControl plugin" ON)
option(WRSR_BUILD_SMART_BAY_ACCESS "Build SmartBayAccess plugin" ON)
option(WRSR_BUILD_ADAPTIVE_SIM_SPEED "Build AdaptiveSimSpeed plugin" ON)
option(WRSR_BUILD_MEDIA_REDIRECTOR "Build MediaRedirector plugin" ON)
option(WRSR_BUILD_FAMILY_REMITTANCES "Build FamilyRemittances (Westpaket) plugin" ON)
option(WRSR_BUILD_LPG_MECHANISIERUNG "Build LPGMechanisierung plugin" ON)
option(WRSR_BUILD_VEB_KLANGWERK "Build VEBKlangwerk plugin" ON)
option(WRSR_BUILD_SHADOW_ECONOMY "Build ShadowEconomy plugin" ON)

# ── Shared third-party dependencies (fetched once into build/_deps) ───────────
include(FetchContent)

FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        docking
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    mINI
    GIT_REPOSITORY https://github.com/metayeti/mINI.git
    GIT_TAG        master
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(imgui mINI)

FetchContent_Populate(minhook)
FetchContent_GetProperties(minhook SOURCE_DIR minhook_SOURCE_DIR)

# ── Shared MinHook static library ─────────────────────────────────────────────
add_library(minhook_lib STATIC
    ${minhook_SOURCE_DIR}/src/buffer.c
    ${minhook_SOURCE_DIR}/src/hook.c
    ${minhook_SOURCE_DIR}/src/trampoline.c
    ${minhook_SOURCE_DIR}/src/hde/hde64.c
)
target_include_directories(minhook_lib PUBLIC ${minhook_SOURCE_DIR}/include)
set_target_properties(minhook_lib PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# ── Shared Dear ImGui static library (DX11 + Win32 + Docking) ──────────────────
add_library(imgui_lib STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp
)
target_include_directories(imgui_lib PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_compile_definitions(imgui_lib PUBLIC IMGUI_IMPL_WIN32_DISABLE_GAMEPAD)
set_target_properties(imgui_lib PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
)

# ── Header-only mINI interface target ─────────────────────────────────────────
add_library(mini_lib INTERFACE)
target_include_directories(mini_lib INTERFACE ${mINI_SOURCE_DIR}/src)

# ── Shared WRSR plugin foundation ─────────────────────────────────────────────
add_subdirectory(common)

# ── Mods ──────────────────────────────────────────────────────────────────────
if(WRSR_BUILD_TRADE_PRICE_LIMITS)
    add_subdirectory(mods/TradePriceLimits)
endif()
if(WRSR_BUILD_CUSTOMS_SPEED_CONTROL)
    add_subdirectory(mods/CustomsSpeedControl)
endif()
if(WRSR_BUILD_SMART_DO_BATCHING)
    add_subdirectory(mods/SmartDOBatching)
endif()
if(WRSR_BUILD_CO_DISPATCH_CONTROL)
    add_subdirectory(mods/CODispatchControl)
endif()
if(WRSR_BUILD_TECH_SERVICE_CONTROL)
    add_subdirectory(mods/TechServiceControl)
endif()
if(WRSR_BUILD_SMART_BAY_ACCESS)
    add_subdirectory(mods/SmartBayAccess)
endif()
if(WRSR_BUILD_ADAPTIVE_SIM_SPEED)
    add_subdirectory(mods/AdaptiveSimSpeed)
endif()
if(WRSR_BUILD_MEDIA_REDIRECTOR)
    add_subdirectory(mods/MediaRedirector)
endif()
if(WRSR_BUILD_FAMILY_REMITTANCES)
    add_subdirectory(mods/FamilyRemittances)
endif()
if(WRSR_BUILD_LPG_MECHANISIERUNG)
    add_subdirectory(mods/LPGMechanisierung)
endif()
if(WRSR_BUILD_VEB_KLANGWERK)
    add_subdirectory(mods/VEBKlangwerk)
endif()
if(WRSR_BUILD_SHADOW_ECONOMY)
    add_subdirectory(mods/ShadowEconomy)
endif()
