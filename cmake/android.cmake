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

include(cmake/artwork.cmake)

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
