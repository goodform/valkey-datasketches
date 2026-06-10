message("src/CMakeLists.txt: Build valkey-datasketches")

set(OBJECT_TARGET datasketches-objects CACHE INTERNAL "Object target for datasketches module")
add_library(${OBJECT_TARGET} OBJECT "")

set_target_properties(
    ${OBJECT_TARGET}
    PROPERTIES
    C_STANDARD 11
    C_STANDARD_REQUIRED ON
    CXX_STANDARD 11
    CXX_STANDARD_REQUIRED ON
    POSITION_INDEPENDENT_CODE ON
)

target_include_directories(${OBJECT_TARGET}
    PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/modules
    ${CMAKE_CURRENT_SOURCE_DIR}/include
)

target_sources(${OBJECT_TARGET}
    PRIVATE
    module.cc
    modules/cpc/cpc.cc
    modules/hll/hll.cc
    modules/theta/theta.cc
    modules/tuple/tuple.cc
    modules/kll/kll.cc
    modules/req/req.cc
    modules/tdigest/tdigest.cc
    modules/longsketch/longsketch.cc
    modules/itemsketch/itemsketch.cc
    modules/countmin/countmin.cc
    modules/reservoir/reservoir.cc
    modules/varopt/varopt.cc
    sketches/algorithms.cc
    sketches/cpc_sketch.cc
    sketches/cpc_union.cc
    sketches/theta_sketch.cc
    sketches/theta_union.cc
    sketches/theta_intersection.cc
    sketches/theta_a_not_b.cc
    sketches/kll_sketch.cc
    sketches/kll_union.cc
    sketches/hll_sketch.cc
    sketches/tdigest_sketch.cc
    sketches/tuple_sketch.cc
    sketches/reservoir_sketch.cc
    sketches/req_sketch.cc
    sketches/req_union.cc
    sketches/varopt_sketch.cc
    sketches/longsketch_sketch.cc
    sketches/itemsketch_sketch.cc
    sketches/countmin_sketch.cc
)

add_library(${DATASKETCHES_MODULE_LIB} SHARED $<TARGET_OBJECTS:${OBJECT_TARGET}>)
add_dependencies(${OBJECT_TARGET} valkey)
target_link_libraries(${OBJECT_TARGET} PUBLIC datasketches_headers)
