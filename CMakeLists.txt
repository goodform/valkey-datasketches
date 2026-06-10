cmake_minimum_required(VERSION 3.17)

include(FetchContent)
include(ExternalProject)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Detect the system architecture
EXECUTE_PROCESS(
    COMMAND uname -m
    COMMAND tr -d '\n'
    OUTPUT_VARIABLE ARCHITECTURE
)

if("${ARCHITECTURE}" STREQUAL "x86_64"
   OR "${ARCHITECTURE}" STREQUAL "aarch64"
   OR "${ARCHITECTURE}" STREQUAL "arm64")
    message("Building valkey-datasketches for ${ARCHITECTURE}")
else()
    message(
        FATAL_ERROR
            "Unsupported architecture: ${ARCHITECTURE}. valkey-datasketches is only supported on x86_64, aarch64 and arm64"
    )
endif()

# Project definition
project(ValkeyDataSketchesModule VERSION 99.99.99 LANGUAGES C CXX)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wno-mismatched-tags -Wno-format")

# Clang related adjustments
set(COMPILER_IS_CLANG OFF)
if (${CMAKE_C_COMPILER_ID} STREQUAL "Clang" OR ${CMAKE_C_COMPILER_ID} STREQUAL "AppleClang")
    set(COMPILER_IS_CLANG ON)
endif()

if (COMPILER_IS_CLANG)
    message(STATUS "Defining VALKEYMODULE_ATTR_COMMON => __attribute__((weak))")
    add_definitions(-DVALKEYMODULE_ATTR_COMMON=__attribute__\(\(weak\)\))
endif()

if(APPLE AND NOT COMPILER_IS_CLANG)
    # Force clang compiler on macOS
    find_program(CLANGPP "clang++")
    find_program(CLANG "clang")
    if(CLANG AND CLANGPP)
          message(STATUS "Found ${CLANGPP}, ${CLANG}")
          set(CMAKE_CXX_COMPILER ${CLANGPP})
          set(CMAKE_C_COMPILER ${CLANG})
    endif()
endif()

# ASAN build option
option(ENABLE_ASAN "Enable Address Sanitizer" OFF)

# ASan flags configuration
if(ENABLE_ASAN)
    message("Building with Address Sanitizer enabled")
    set(ASAN_FLAGS "-fsanitize=address")
endif()

# Set the name of the datasketches shared library
set(DATASKETCHES_MODULE_LIB datasketches)

option(BUILD_RELEASE "Build only valkey-datasketches module" OFF)
option(ENABLE_UNIT_TESTS "Build the module and runs unit tests" ON)
option(ENABLE_INTEGRATION_TESTS "Build the module and runs integration tests" ON)

# Valkey version
if(NOT VALKEY_VERSION)
    set(VALKEY_VERSION unstable)
endif()
message("Valkey version: ${VALKEY_VERSION}")

# Shared dependency cache. Heavy, version-pinned dependencies (Valkey source +
# build, GoogleTest) are identical across git worktrees, so by default they are
# placed in a shared location keyed by Valkey version. This lets multiple
# worktrees reuse a single compiled Valkey instead of rebuilding 200MB+ each
# time. Override with -DDEPS_CACHE_DIR=... or the VALKEY_DS_DEPS_CACHE env var;
# fall back to the per-build-tree location to preserve the original behavior.
if(NOT DEPS_CACHE_DIR)
    if(DEFINED ENV{VALKEY_DS_DEPS_CACHE})
        set(DEPS_CACHE_DIR "$ENV{VALKEY_DS_DEPS_CACHE}")
    else()
        set(DEPS_CACHE_DIR "${CMAKE_BINARY_DIR}/_deps")
    endif()
endif()

# Isolate the cache by build variant. An ASan build of Valkey is binary
# incompatible with a non-ASan one, so they must not share the same compiled
# artifacts; append a variant suffix to keep them in separate subdirectories.
if(ENABLE_ASAN)
    set(DEPS_CACHE_DIR "${DEPS_CACHE_DIR}/asan")
else()
    set(DEPS_CACHE_DIR "${DEPS_CACHE_DIR}/default")
endif()
message("Dependency cache dir: ${DEPS_CACHE_DIR}")

# Keep GoogleTest's FetchContent artifacts in the shared cache as well.
set(FETCHCONTENT_BASE_DIR "${DEPS_CACHE_DIR}" CACHE PATH "Shared FetchContent base dir")

# Allow using a local Valkey source directory instead of cloning from GitHub.
# Set with -DVALKEY_SOURCE_DIR=/path/to/valkey or the VALKEY_SOURCE_DIR env var.
if(NOT VALKEY_SOURCE_DIR)
    if(DEFINED ENV{VALKEY_SOURCE_DIR})
        set(VALKEY_SOURCE_DIR "$ENV{VALKEY_SOURCE_DIR}")
    endif()
endif()

# Define the Valkey directories used when building from source. The path is
# keyed by version so that worktrees needing a different VALKEY_VERSION do not
# collide on the same cache entry.
set(VALKEY_DOWNLOAD_DIR "${DEPS_CACHE_DIR}/valkey-${VALKEY_VERSION}")
set(VALKEY_BIN_DIR "${VALKEY_DOWNLOAD_DIR}/src/valkey/src")

# Compiler flags that can be overridden in command line
if(NOT CFLAGS)
    set(CFLAGS "-g -O3 -fno-omit-frame-pointer -Wall -Werror -Wextra")
endif()

# Add ASan flags if enabled
if(ENABLE_ASAN)
    set(CFLAGS "${CFLAGS} ${ASAN_FLAGS}")
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} ${ASAN_FLAGS}")
    set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} ${ASAN_FLAGS}")
endif()

# Determine Valkey build command depending on build type
if((BUILD_RELEASE OR ENABLE_UNIT_TESTS) AND NOT ENABLE_INTEGRATION_TESTS)
    set(VALKEY_BUILD_CMD ${CMAKE_COMMAND} -E echo "Skipping valkey build step")
else()
    if(ENABLE_ASAN)
        set(VALKEY_BUILD_CMD make -j SANITIZER=address)
    else()
        set(VALKEY_BUILD_CMD make -j)
    endif()
endif()

# Define the paths for the copied files
set(VALKEY_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/src/include")
set(VALKEY_BINARY_DEST "${CMAKE_CURRENT_SOURCE_DIR}/tst/integration/.build/binaries/${VALKEY_VERSION}")

if(DEFINED VALKEY_SOURCE_DIR)
    message("Using local Valkey source: ${VALKEY_SOURCE_DIR}")
    if(NOT EXISTS "${VALKEY_SOURCE_DIR}/src/valkeymodule.h")
        message(FATAL_ERROR "valkeymodule.h not found in ${VALKEY_SOURCE_DIR}/src/")
    endif()

    # Copy header from local source
    execute_process(
        COMMAND ${CMAKE_COMMAND} -E make_directory ${VALKEY_INCLUDE_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            ${VALKEY_SOURCE_DIR}/src/valkeymodule.h
            ${VALKEY_INCLUDE_DIR}/valkeymodule.h
    )

    # Only build valkey-server if integration tests are enabled
    if(ENABLE_INTEGRATION_TESTS)
        ExternalProject_Add(
            valkey
            SOURCE_DIR ${VALKEY_SOURCE_DIR}
            PREFIX ${VALKEY_DOWNLOAD_DIR}
            CONFIGURE_COMMAND ""
            BUILD_COMMAND ${VALKEY_BUILD_CMD}
            INSTALL_COMMAND ""
            BUILD_IN_SOURCE 1
            DOWNLOAD_COMMAND ""
            UPDATE_COMMAND ""
        )
    else()
        # Dummy target — no build needed, header already copied
        add_custom_target(valkey
            COMMAND ${CMAKE_COMMAND} -E echo "Using local Valkey headers from ${VALKEY_SOURCE_DIR}"
        )
    endif()
else()
    ExternalProject_Add(
        valkey
        GIT_REPOSITORY https://github.com/valkey-io/valkey.git
        GIT_TAG ${VALKEY_VERSION}
        GIT_SHALLOW ON
        GIT_DEPTH 1
        PREFIX ${VALKEY_DOWNLOAD_DIR}
        CONFIGURE_COMMAND ""
        BUILD_COMMAND ${VALKEY_BUILD_CMD}
        INSTALL_COMMAND ""
        BUILD_IN_SOURCE 1
    )

    ExternalProject_Add_Step(
        valkey
        copy_header_files
        COMMENT "Copying header files to include/ directory"
        DEPENDEES download
        DEPENDERS configure
        COMMAND ${CMAKE_COMMAND} -E make_directory ${VALKEY_INCLUDE_DIR}
        COMMAND ${CMAKE_COMMAND} -E copy ${VALKEY_DOWNLOAD_DIR}/src/valkey/src/valkeymodule.h ${VALKEY_INCLUDE_DIR}/valkeymodule.h
        ALWAYS 1
    )
endif()

# Integration tests require the valkey-test-framework
if(ENABLE_INTEGRATION_TESTS)
    # Copy the valkey-server binary after building
    add_custom_command(TARGET valkey
        POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory ${VALKEY_BINARY_DEST}
        COMMAND ${CMAKE_COMMAND} -E copy ${VALKEY_BIN_DIR}/valkey-server ${VALKEY_BINARY_DEST}/valkey-server
        COMMENT "Copied valkey-server to destination directory"
    )

    # Define valkey-test-framework commit id
    set(VALKEY_TEST_FRAMEWORK_COMMIT "9fb28b74efd122324db00498a2fde6e5d281c90f" CACHE STRING "Valkey-test-framework commit to use")
    set(VALKEY_TEST_FRAMEWORK_DOWNLOAD_DIR "${CMAKE_CURRENT_BINARY_DIR}/_deps/valkey-test-framework-src")

    ExternalProject_Add(
        valkey-test-framework
        GIT_REPOSITORY https://github.com/valkey-io/valkey-test-framework.git
        GIT_TAG ${VALKEY_TEST_FRAMEWORK_COMMIT}
        GIT_SHALLOW FALSE
        PREFIX "${VALKEY_TEST_FRAMEWORK_DOWNLOAD_DIR}"
        CONFIGURE_COMMAND ""
        BUILD_COMMAND ""
        INSTALL_COMMAND ""
    )

    ExternalProject_Add_Step(
        valkey-test-framework
        copy_pytest_files
        COMMENT "Copying pytest files to tst/integration directory"
        DEPENDEES build
        COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_SOURCE_DIR}/tst/integration
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${VALKEY_TEST_FRAMEWORK_DOWNLOAD_DIR}/src/valkey-test-framework/src ${CMAKE_CURRENT_SOURCE_DIR}/tst/integration/valkeytests
    )
endif()

# Disable Doxygen documentation generation
set(BUILD_DOCUMENTATION OFF)
set(CODE_COVERAGE OFF)

# Fix for linking error when code coverage is enabled on ARM
if(CODE_COVERAGE AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_link_options("--coverage")
endif()

# Set C & C++ standard versions
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED True)
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED True)

# Additional flags
set(ADDITIONAL_FLAGS "-fPIC")

set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} ${CFLAGS} ${ADDITIONAL_FLAGS}")
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} ${CFLAGS} ${ADDITIONAL_FLAGS}")
message("CMAKE_C_FLAGS: ${CMAKE_C_FLAGS}")
message("CMAKE_CXX_FLAGS: ${CMAKE_CXX_FLAGS}")

# ---------------------------------------------------------------------------
# Apache DataSketches C++ (header-only). Fetched but NOT built via its own
# CMake: its top-level target is also named "datasketches" and would collide
# with our module library target. Pointing SOURCE_SUBDIR at a non-existent
# directory makes FetchContent_MakeAvailable skip add_subdirectory(), so we
# only obtain the sources and wire up the include paths ourselves.
# ---------------------------------------------------------------------------
FetchContent_Declare(
    datasketches_cpp
    GIT_REPOSITORY https://github.com/apache/datasketches-cpp.git
    GIT_TAG 5.2.0
    GIT_SHALLOW ON
    SOURCE_SUBDIR _skip_datasketches_cmake_
)
FetchContent_MakeAvailable(datasketches_cpp)

add_library(datasketches_headers INTERFACE)
target_include_directories(datasketches_headers SYSTEM INTERFACE
    ${datasketches_cpp_SOURCE_DIR}/common/include
    ${datasketches_cpp_SOURCE_DIR}/cpc/include
    ${datasketches_cpp_SOURCE_DIR}/hll/include
    ${datasketches_cpp_SOURCE_DIR}/theta/include
    ${datasketches_cpp_SOURCE_DIR}/tuple/include
    ${datasketches_cpp_SOURCE_DIR}/kll/include
    ${datasketches_cpp_SOURCE_DIR}/quantiles/include
    ${datasketches_cpp_SOURCE_DIR}/req/include
    ${datasketches_cpp_SOURCE_DIR}/fi/include
    ${datasketches_cpp_SOURCE_DIR}/sampling/include
    ${datasketches_cpp_SOURCE_DIR}/count/include
    ${datasketches_cpp_SOURCE_DIR}/tdigest/include
)

add_subdirectory(src)

if(ENABLE_UNIT_TESTS OR ENABLE_INTEGRATION_TESTS)
    add_subdirectory(tst)
endif()

if(ENABLE_INTEGRATION_TESTS)
    message("adding test target")
    add_custom_target(test
        COMMENT "Run valkey-datasketches integration tests"
        USES_TERMINAL
        COMMAND rm -rf ${CMAKE_BINARY_DIR}/tst/integration
        COMMAND mkdir -p ${CMAKE_BINARY_DIR}/tst/integration
        COMMAND cp -rp ${CMAKE_SOURCE_DIR}/tst/integration/. ${CMAKE_BINARY_DIR}/tst/integration/
        COMMAND echo "[TARGET] begin integration tests"
        COMMAND ${CMAKE_SOURCE_DIR}/tst/integration/run.sh "test" ${CMAKE_SOURCE_DIR}
        COMMAND echo "[TARGET] end integration tests")
endif()
