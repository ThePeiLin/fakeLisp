# fuv: optional libuv binding for fakeLisp.
#
# This directory is added to the main fakeLisp build with
#   add_subdirectory(fuv)
# when FKL_BUILD_FUV is enabled.  It deliberately has no bundled copy of
# libuv: use the libuv installed on the system (or provided by the parent
# project / package manager).

cmake_minimum_required(VERSION 3.24)

if(NOT TARGET fkl)
    message(FATAL_ERROR
        "fuv must be added as a subdirectory of the fakeLisp build "
        "(target 'fkl' is missing).")
endif()

get_filename_component(FUV_FAKELISP_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/.." ABSOLUTE)

if(NOT DEFINED LIB_PATH)
    set(LIB_PATH "${CMAKE_BINARY_DIR}/lib")
endif()

# ---------------------------------------------------------------------------
# locate libuv
# ---------------------------------------------------------------------------

# Prefer a target that is already available (for example a libuv added by the
# parent project or by vcpkg).
if(TARGET uv)
    set(FUV_LIBUV_TARGET uv)
elseif(TARGET uv_a)
    set(FUV_LIBUV_TARGET uv_a)
else()
    find_package(libuv CONFIG QUIET)

    if(TARGET uv)
        set(FUV_LIBUV_TARGET uv)
    elseif(TARGET uv_a)
        set(FUV_LIBUV_TARGET uv_a)
    else()
        find_package(PkgConfig QUIET)
        if(PkgConfig_FOUND)
            pkg_check_modules(FUV_PKG_LIBUV QUIET IMPORTED_TARGET libuv)
        endif()

        if(TARGET PkgConfig::FUV_PKG_LIBUV)
            set(FUV_LIBUV_TARGET PkgConfig::FUV_PKG_LIBUV)
        else()
            find_path(FUV_LIBUV_INCLUDE_DIR NAMES uv.h)
            find_library(FUV_LIBUV_LIBRARY NAMES uv libuv uv_a libuv_a)

            if(NOT FUV_LIBUV_INCLUDE_DIR OR NOT FUV_LIBUV_LIBRARY)
                message(FATAL_ERROR
                    "libuv was not found. Install the libuv development "
                    "package (for example libuv1-dev on Debian/Ubuntu, "
                    "libuv-devel on Fedora, or 'vcpkg install libuv') "
                    "and re-run CMake.")
            endif()

            add_library(fuv_libuv UNKNOWN IMPORTED)
            set_target_properties(fuv_libuv PROPERTIES
                IMPORTED_LOCATION "${FUV_LIBUV_LIBRARY}"
                INTERFACE_INCLUDE_DIRECTORIES "${FUV_LIBUV_INCLUDE_DIR}")
            set(FUV_LIBUV_TARGET fuv_libuv)
        endif()
    endif()
endif()

set(FUV_PLATFORM_LIBS ${LINK_TARGET})
if(WIN32)
    list(APPEND FUV_PLATFORM_LIBS
        ws2_32 iphlpapi userenv advapi32 psapi shell32 user32 ole32 uuid)
else()
    find_package(Threads REQUIRED)
    list(APPEND FUV_PLATFORM_LIBS Threads::Threads ${CMAKE_DL_LIBS})
endif()

# ---------------------------------------------------------------------------
# generate fuv-macros.h from the installed libuv headers
# ---------------------------------------------------------------------------

set(FUV_HEADER_TARGET fuv-header)
set(FUV_MACRO_HEADER "${CMAKE_CURRENT_BINARY_DIR}/fuv-macros.h")

add_executable(${FUV_HEADER_TARGET}
    "${CMAKE_CURRENT_SOURCE_DIR}/tools/fuv-header.c")

target_include_directories(${FUV_HEADER_TARGET} PRIVATE
    "${FUV_FAKELISP_ROOT}/include"
    "${FUV_FAKELISP_ROOT}/3rd/argtable3"
    "${CMAKE_CURRENT_BINARY_DIR}")

target_link_libraries(${FUV_HEADER_TARGET} PRIVATE
    fkl
    argtable3
    ${FUV_LIBUV_TARGET}
    ${FUV_PLATFORM_LIBS})

if(COMMAND target_define_relative_file)
    target_define_relative_file(${FUV_HEADER_TARGET})
endif()

add_custom_command(
    OUTPUT "${FUV_MACRO_HEADER}"
    COMMAND $<TARGET_FILE:${FUV_HEADER_TARGET}>
            -o "${FUV_MACRO_HEADER}"
    DEPENDS ${FUV_HEADER_TARGET}
    VERBATIM)

add_custom_target(fuv-macros ALL DEPENDS "${FUV_MACRO_HEADER}")
set_source_files_properties("${FUV_MACRO_HEADER}" PROPERTIES GENERATED TRUE)

# ---------------------------------------------------------------------------
# fuv native module
# ---------------------------------------------------------------------------

file(GLOB FUV_SOURCE CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c")

add_library(fuv SHARED ${FUV_SOURCE} "${FUV_MACRO_HEADER}")
add_dependencies(fuv fuv-macros)
set_target_properties(fuv PROPERTIES PREFIX "")

target_include_directories(fuv PRIVATE "${CMAKE_CURRENT_BINARY_DIR}")
target_link_libraries(fuv PRIVATE
    fkl
    ${FUV_LIBUV_TARGET}
    ${FUV_PLATFORM_LIBS})

if(COMMAND target_define_relative_file)
    target_define_relative_file(fuv)
endif()

if(MSVC)
    add_custom_command(TARGET fuv POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy
                $<TARGET_FILE:fuv> "${LIB_PATH}"
        COMMENT "Copying fuv"
        VERBATIM)
else()
    set_target_properties(fuv PROPERTIES
        LIBRARY_OUTPUT_DIRECTORY "${LIB_PATH}")
endif()

if(FANALYZER AND DEFINED FANALYZER_OPTIONS)
    target_compile_options(fuv PRIVATE ${FANALYZER_OPTIONS})
endif()

# ---------------------------------------------------------------------------
# small C examples / manual tests
# ---------------------------------------------------------------------------

add_executable(fuv-test-dns "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/dns.c")
target_link_libraries(fuv-test-dns PRIVATE
    ${FUV_LIBUV_TARGET} ${FUV_PLATFORM_LIBS})

add_executable(fuv-test-fs-event
    "${CMAKE_CURRENT_SOURCE_DIR}/tests/c/fs_event.c")
target_link_libraries(fuv-test-fs-event PRIVATE
    ${FUV_LIBUV_TARGET} ${FUV_PLATFORM_LIBS})

if(COMMAND target_define_relative_file)
    target_define_relative_file(fuv-test-dns)
    target_define_relative_file(fuv-test-fs-event)
endif()

# ---------------------------------------------------------------------------
# tests
# ---------------------------------------------------------------------------

if(DEFINED INTERPRETER_TARGET_NAME AND TARGET ${INTERPRETER_TARGET_NAME})
    set(FUV_TEST_EXECUTABLE "$<TARGET_FILE:${INTERPRETER_TARGET_NAME}>")
elseif(TARGET fakeLisp)
    set(FUV_TEST_EXECUTABLE "$<TARGET_FILE:fakeLisp>")
else()
    find_program(FUV_TEST_EXECUTABLE NAMES fakeLisp)
endif()

if(FUV_TEST_EXECUTABLE)
    add_test(NAME test-fuv
        COMMAND ${FUV_TEST_EXECUTABLE}
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/main.fkl"
        WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
    set_tests_properties(test-fuv PROPERTIES
        ENVIRONMENT "FKL_PATH=${LIB_PATH}")
endif()
