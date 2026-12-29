# The Android player: SDL and one library with everything else, which the
# Gradle project in android/ packs. Included only with PSII_APP.
set(PSII_VERSION "development" CACHE STRING "Version shown in the report of a phone")
option(PSII_TRIAL "Add the entry for recordings. Never for a release" OFF)
set(SDL_SHARED ON CACHE BOOL "" FORCE)
set(SDL_STATIC OFF CACHE BOOL "" FORCE)
set(SDL_TEST OFF CACHE BOOL "" FORCE)
# Its messages name source files. Keep the folders of this computer out.
add_compile_options("-ffile-prefix-map=${PSII_SDL}=SDL2")
add_subdirectory("${PSII_SDL}" sdl2 EXCLUDE_FROM_ALL)

# The NDK's compiler does not know #embed yet. Write the same bytes as text,
# read them back and compare before anything uses them.
set(art "${PROJECT_SOURCE_DIR}/src/app/art/r4.bmp")
set(art_text "${CMAKE_CURRENT_BINARY_DIR}/r4.inc")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${art}")
if("${art}" IS_NEWER_THAN "${art_text}")
    file(READ "${art}" bytes HEX)
    string(REGEX REPLACE "(..)" "0x\\1," text "${bytes}")
    file(WRITE "${art_text}" "${text}\n")
    file(READ "${art_text}" back)
    string(REGEX REPLACE "0x|,|\n" "" back "${back}")
    if(NOT back STREQUAL bytes)
        file(REMOVE "${art_text}")
        message(FATAL_ERROR "The artwork did not survive the conversion to text")
    endif()
    unset(bytes)
    unset(text)
    unset(back)
endif()
set_property(SOURCE src/app/artwork.cpp APPEND PROPERTY COMPILE_DEFINITIONS "PSII_ARTWORK=\"${art_text}\"")
set_property(SOURCE src/app/artwork.cpp APPEND PROPERTY OBJECT_DEPENDS "${art_text}")

add_library(main SHARED ${player_ui_files} src/app/main.cpp src/app/entry_android.cpp src/app/host_android.cpp)
target_compile_definitions(main PRIVATE "PSII_VERSION=\"${PSII_VERSION}\"")
target_compile_options(main PRIVATE -O3 -ffp-contract=off ${tuning}
    $<$<COMPILE_LANGUAGE:CXX>:-fvisibility-inlines-hidden>)
target_link_libraries(main PRIVATE player_storage SDL2::SDL2 log)
target_link_options(main PRIVATE ${tuning} -Wl,-Bsymbolic)
if(PSII_TRIAL)
    target_sources(main PRIVATE tests/trial_android.cpp)
    target_compile_definitions(main PRIVATE PSII_TRIAL)
    # Android only packs and unpacks files with the name of a library.
    set_target_properties(console_run save_tests platform_tests PROPERTIES PREFIX lib SUFFIX .so)
endif()
