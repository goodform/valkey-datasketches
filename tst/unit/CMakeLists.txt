#########################################
# Define unit tests
#########################################
message("tst/unit/CMakeLists.txt: Define unit tests")

file(GLOB_RECURSE UNIT_TEST_SRC "*.cc")

#########################################
# Tell Cmake how to run the unit tests
#########################################

add_executable(unitTests ${UNIT_TEST_SRC}
    ${PROJECT_SOURCE_DIR}/src/sketches/algorithms.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/cpc_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/cpc_union.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/theta_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/theta_union.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/theta_intersection.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/theta_a_not_b.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/tuple_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/kll_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/kll_union.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/hll_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/reservoir_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/req_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/req_union.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/longsketch_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/itemsketch_sketch.cc
    ${PROJECT_SOURCE_DIR}/src/sketches/countmin_sketch.cc
)

if(ENABLE_ASAN)
    message(STATUS "Enabling Address Sanitizer for unit tests")
    set(GTEST_PROPERTIES "${CMAKE_CXX_FLAGS}")
else()
    set(GTEST_PROPERTIES "")
endif()

set_target_properties(
    unitTests
    PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    CXX_STANDARD 11
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
    COMPILE_FLAGS "${GTEST_PROPERTIES} -Wall -Wextra"
)

target_include_directories(unitTests
    PRIVATE
    ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(unitTests
    GTest::gtest_main
    GTest::gmock_main
    datasketches_headers
)

gtest_discover_tests(unitTests
    TEST_PREFIX unit_
    TEST_LIST unit_gtests
    DISCOVERY_TIMEOUT 59
)

set_tests_properties(${unit_gtests} PROPERTIES
    TIMEOUT 10
    LABELS UnitTests
)

add_custom_target(unit
    COMMAND ${CMAKE_BINARY_DIR}/tst/unit/unitTests
    DEPENDS unitTests
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running unit tests..."
)
