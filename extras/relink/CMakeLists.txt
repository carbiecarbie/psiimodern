# SPDX-License-Identifier: GPL-3.0-or-later
# Optional downstream build. The normal player and tests use the pinned library.
cmake_minimum_required(VERSION 3.22...3.24)
project(PSIIModernAlternateFM LANGUAGES C CXX)

set(PSII_FM_SOURCE "" CACHE PATH "Directory with your ym3438.c and ym3438.h")
foreach(file ym3438.c ym3438.h)
    if(NOT IS_ABSOLUTE "${PSII_FM_SOURCE}" OR NOT EXISTS "${PSII_FM_SOURCE}/${file}")
        message(FATAL_ERROR "Set PSII_FM_SOURCE to an absolute folder containing ${file}")
    endif()
endforeach()
if(BUILD_TESTING)
    message(FATAL_ERROR "Use a fresh player-only build directory with BUILD_TESTING=OFF")
endif()
set(BUILD_TESTING OFF CACHE BOOL "Player-only build" FORCE)
add_subdirectory(../.. player)
set_target_properties(opn2 PROPERTIES
    SOURCES "${PSII_FM_SOURCE}/ym3438.c"
    INCLUDE_DIRECTORIES "${PSII_FM_SOURCE}"
    INTERFACE_INCLUDE_DIRECTORIES "${PSII_FM_SOURCE}"
    INTERFACE_SYSTEM_INCLUDE_DIRECTORIES "${PSII_FM_SOURCE}")
# The faster steps of the player copy the original library. Use yours alone.
target_compile_definitions(sound PRIVATE PSII_FM_LIBRARY)
message(STATUS "Custom FM source for this player: ${PSII_FM_SOURCE}")
