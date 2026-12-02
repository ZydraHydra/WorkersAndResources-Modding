add_library(LPGMechanisierung SHARED
    src/lpg_mechanisierung/main.cpp
    src/lpg_mechanisierung/config.cpp
    src/lpg_mechanisierung/field_hook.cpp
    "${CMAKE_SOURCE_DIR}/src/overlay/mod_overlay.cpp"
)

set_target_properties(LPGMechanisierung PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

target_include_directories(LPGMechanisierung PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/lpg_mechanisierung"
    "${CMAKE_SOURCE_DIR}/src/overlay"
)

target_link_libraries(LPGMechanisierung PRIVATE
    wrsr_common
    minhook_lib
    imgui_lib
    mini_lib
    d3d11
    dxgi
    d3dcompiler
)

target_compile_definitions(LPGMechanisierung PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
    WRSR_CUSTOM_GRML_PLUGIN_INIT
)

wrsr_configure_mod_version(LPGMechanisierung "${CMAKE_CURRENT_SOURCE_DIR}")
wrsr_embed_offsets(LPGMechanisierung "${CMAKE_CURRENT_SOURCE_DIR}/config/offsets.ini")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LPGMechanisierung.ini")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/LPGMechanisierung.ini"
        "${CMAKE_CURRENT_BINARY_DIR}/LPGMechanisierung.ini"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LPGMechanisierung.grml.json")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/LPGMechanisierung.grml.json"
        "${CMAKE_CURRENT_BINARY_DIR}/LPGMechanisierung.grml.json"
        COPYONLY
    )
endif()

if(MSVC)
    target_compile_options(LPGMechanisierung PRIVATE
        /W4
        /WX-
        /wd4100
        /wd4201
        /MP
        /sdl-
        /GS-
    )
    target_link_options(LPGMechanisierung PRIVATE
        /DEBUG:FULL
        /PDB:$<TARGET_FILE_DIR:LPGMechanisierung>/LPGMechanisierung.pdb
    )
endif()
