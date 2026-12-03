add_library(VEBKlangwerk SHARED
    src/main.cpp
    src/config.cpp
    src/music_scanner.cpp
    src/playlist.cpp
    src/audio_decoder.cpp
    src/audio_hooks.cpp
    src/ui_player.cpp
)

set_target_properties(VEBKlangwerk PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

target_include_directories(VEBKlangwerk PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_SOURCE_DIR}/third_party/miniaudio"
)

target_link_libraries(VEBKlangwerk PRIVATE
    wrsr_common
    mini_lib
    shell32
)

target_compile_definitions(VEBKlangwerk PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)

wrsr_configure_mod_version(VEBKlangwerk "${CMAKE_CURRENT_SOURCE_DIR}")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VEBKlangwerk.ini")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/VEBKlangwerk.ini"
        "${CMAKE_CURRENT_BINARY_DIR}/VEBKlangwerk.ini"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/VEBKlangwerk.ui.yaml")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/VEBKlangwerk.ui.yaml"
        "${CMAKE_CURRENT_BINARY_DIR}/VEBKlangwerk.ui.yaml"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/locales")
    file(COPY "${CMAKE_CURRENT_SOURCE_DIR}/locales"
         DESTINATION "${CMAKE_CURRENT_BINARY_DIR}")
endif()

if(MSVC)
    target_compile_options(VEBKlangwerk PRIVATE
        /W4
        /WX-
        /wd4100
        /wd4201
        /MP
        /sdl-
        /GS-
    )
    target_link_options(VEBKlangwerk PRIVATE
        /DEBUG:FULL
        /PDB:$<TARGET_FILE_DIR:VEBKlangwerk>/VEBKlangwerk.pdb
    )
endif()
