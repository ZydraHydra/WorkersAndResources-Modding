add_library(FamilyRemittances SHARED
    src/main.cpp
    src/RemittanceEngine.cpp
    src/RemittanceHooks.cpp
    src/RemittanceUI.cpp
)

set_target_properties(FamilyRemittances PROPERTIES
    MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
)

target_include_directories(FamilyRemittances PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(FamilyRemittances PRIVATE
    wrsr_common
    mini_lib
)

target_compile_definitions(FamilyRemittances PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
    UNICODE
    _UNICODE
)

wrsr_configure_mod_version(FamilyRemittances "${CMAKE_CURRENT_SOURCE_DIR}")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/FamilyRemittances.ini")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/FamilyRemittances.ini"
        "${CMAKE_CURRENT_BINARY_DIR}/FamilyRemittances.ini"
        COPYONLY
    )
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/FamilyRemittances.grml.json")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/FamilyRemittances.grml.json"
        "${CMAKE_CURRENT_BINARY_DIR}/FamilyRemittances.grml.json"
        COPYONLY
    )
endif()

if(MSVC)
    target_compile_options(FamilyRemittances PRIVATE
        /W4
        /WX-
        /wd4100
        /wd4201
        /MP
        /sdl-
        /GS-
    )
    target_link_options(FamilyRemittances PRIVATE
        /DEBUG:FULL
        /PDB:$<TARGET_FILE_DIR:FamilyRemittances>/FamilyRemittances.pdb
    )
endif()
