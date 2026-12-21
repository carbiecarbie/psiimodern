# The trial sources stay outside the worktree. Pin the file list as well as every
# input, so a locally changed library cannot silently become the timing reference.
function(check_component name digest)
    set(manifest "${PSII_INPUTS}/${name}.json")
    file(SHA256 "${manifest}" actual)
    if(NOT actual STREQUAL digest)
        message(FATAL_ERROR "Unexpected ${name} manifest")
    endif()
    file(READ "${manifest}" catalog)
    string(JSON count LENGTH "${catalog}" files)
    math(EXPR last "${count} - 1")
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${manifest}")
    foreach(i RANGE ${last})
        string(JSON path GET "${catalog}" files ${i} path)
        string(JSON expected GET "${catalog}" files ${i} sha256)
        set(file "${PSII_INPUTS}/${name}/${path}")
        file(SHA256 "${file}" actual)
        if(NOT expected STREQUAL actual)
            message(FATAL_ERROR "Modified input: ${name}/${path}")
        endif()
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${file}")
    endforeach()
endfunction()

if(BUILD_TESTING)
check_component(Moira 8e795a67197ec0922303301d648d872de9d189165cba79e395ecc77fc1476c57)
# Keep the original source tree intact. Generate the one 68000 specialization
# locally. See the independent pin tests for MOVEM.L's final, discarded read.
set(moira_root "${PSII_INPUTS}/Moira/Moira")
set(moira_dir "${CMAKE_CURRENT_BINARY_DIR}/moira")
file(READ "${PSII_INPUTS}/Moira.json" moira_files)
string(JSON n LENGTH "${moira_files}" files)
math(EXPR last "${n} - 1")
foreach(i RANGE ${last})
    string(JSON rel GET "${moira_files}" files ${i} path)
    if(rel MATCHES "^Moira/(.+[.](cpp|h)|LICENSE)$")
        set(path "${CMAKE_MATCH_1}")
        if(path STREQUAL "MoiraExec_cpp.h")
            file(READ "${moira_root}/${path}" original)
            set(old "constexpr bool readAhead = S == Long && compat != Compatibility::MAME && compat != Compatibility::UAE")
            string(FIND "${original}" "${old}" hit)
            string(FIND "${original}" "${old}" tail REVERSE)
            if(hit LESS 0 OR NOT hit EQUAL tail)
                message(FATAL_ERROR "Unexpected Moira MOVEM implementation")
            endif()
            string(REPLACE "${old}" "constexpr bool readAhead = C != Core::C68000 && S == Long && compat != Compatibility::MAME && compat != Compatibility::UAE" adapted "${original}")
            file(CONFIGURE OUTPUT "${moira_dir}/${path}" CONTENT "${adapted}" @ONLY)
        else()
            configure_file("${moira_root}/${path}" "${moira_dir}/${path}" COPYONLY)
        endif()
    endif()
endforeach()
add_library(moira STATIC)
target_sources(moira PRIVATE
    "${moira_dir}/Moira.cpp" "${moira_dir}/MoiraDebugger.cpp"
    "${moira_dir}/MoiraCore68000.cpp" "${moira_dir}/MoiraCore68010.cpp"
    "${moira_dir}/MoiraCore68020.cpp" "${moira_dir}/Cache/Cache.cpp"
    "${moira_dir}/FPU/MFloat80.cpp" "${moira_dir}/FPU/FpuEnv.cpp"
    "${moira_dir}/FPU/FpuEnvMath.cpp" "${moira_dir}/FPU/FpuFormats.cpp"
    "${moira_dir}/FPU/FPU.cpp" "${moira_dir}/MMU/MMU030.cpp" "${moira_dir}/MMU/MMU040.cpp")
target_include_directories(moira SYSTEM PUBLIC "${moira_dir}")
target_compile_definitions(moira PUBLIC MOIRA_PRECISE_TIMING=true
    MOIRA_EMULATE_ADDRESS_ERROR=true MOIRA_EMULATE_BUS_ERROR=true
    MOIRA_ENABLE_DASM=false MOIRA_EMULATE_ICACHE=false MOIRA_EMULATE_DCACHE=false)
if(MINGW)
    target_compile_options(moira PRIVATE -Wa,-mbig-obj -g0)
    # Only CPUModel::M68000 runs. Keep the unexecuted 68010/68020/FPU/MMU/debugger
    # units linked identically while avoiding dead-code template optimization time.
    set_source_files_properties(
        "${moira_dir}/MoiraCore68010.cpp" "${moira_dir}/MoiraCore68020.cpp"
        "${moira_dir}/MoiraDebugger.cpp" "${moira_dir}/Cache/Cache.cpp"
        "${moira_dir}/FPU/MFloat80.cpp" "${moira_dir}/FPU/FpuEnv.cpp"
        "${moira_dir}/FPU/FpuEnvMath.cpp" "${moira_dir}/FPU/FpuFormats.cpp"
        "${moira_dir}/FPU/FPU.cpp" "${moira_dir}/MMU/MMU030.cpp" "${moira_dir}/MMU/MMU040.cpp"
        PROPERTIES COMPILE_OPTIONS "-O0")
    if(NOT PSII_ROM)
        # Cartridge-free CI runs only short 68000 vector tests; avoid paying full
        # template optimization twice while local final-build compiles in parallel.
        set_source_files_properties("${moira_dir}/MoiraCore68000.cpp" PROPERTIES COMPILE_OPTIONS "-O1")
    endif()
endif()

check_component(z80-from-schematics 1ad22056c1b52aeef649784625e9e2e3bbf74de30aa88c3a6e3db44fe01524d3)
set(rz80_dir "${PSII_INPUTS}/z80-from-schematics/cmodel")
# cfast includes the same five C files. Compile them exactly once. Both
# half-clock stepping and grouped stepping run on the same chip state.
find_package(Python3 3.11 REQUIRED COMPONENTS Interpreter)
set(fast_dir "${PSII_INPUTS}/z80-from-schematics/cfast")
set(table_dir "${CMAKE_CURRENT_BINARY_DIR}/phase-tables")
add_executable(phase_tables "${fast_dir}/dump_tables.c")
set(phase_headers)
foreach(name enum labels t1p_labels cases steps)
    list(APPEND phase_headers "${table_dir}/z80_fast_${name}.h")
endforeach()
add_custom_command(OUTPUT ${phase_headers}
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${table_dir}"
    COMMAND "${CMAKE_COMMAND}" "-DTOOL=$<TARGET_FILE:phase_tables>"
        "-DOUTPUT=${table_dir}/tables.json" -P "${CMAKE_CURRENT_LIST_DIR}/phase_tables.cmake"
    COMMAND Python3::Interpreter -I -S -B "${fast_dir}/gen_fast.py" "${table_dir}/tables.json" "${table_dir}"
    DEPENDS phase_tables "${fast_dir}/gen_fast.py" "${CMAKE_CURRENT_LIST_DIR}/phase_tables.cmake"
    VERBATIM)
add_library(rz80 STATIC src/console/phases.c ${phase_headers})
target_include_directories(rz80 SYSTEM PUBLIC "${rz80_dir}" "${fast_dir}" PRIVATE "${table_dir}")
endif()

check_component(Nuked-OPN2 496aaa55924e99cf638c19ca163a7643c7ac92d18896e16bd613fe2d7b91bdb3)
add_library(opn2 STATIC "${PSII_INPUTS}/Nuked-OPN2/ym3438.c")
target_include_directories(opn2 SYSTEM PUBLIC "${PSII_INPUTS}/Nuked-OPN2")
