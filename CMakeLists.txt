cmake_minimum_required(VERSION 3.21)
project(pxs-faust VERSION 0.1.0 LANGUAGES CXX)

option(PXS_FAUST_BUILD_TESTS "Build DSP tests" ${PROJECT_IS_TOP_LEVEL})

add_library(pxs_faust STATIC src/Effects.cpp)
add_library(pxs::faust ALIAS pxs_faust)
set_target_properties(pxs_faust PROPERTIES POSITION_INDEPENDENT_CODE ON AUTOMOC OFF)
target_compile_features(pxs_faust PUBLIC cxx_std_20)
target_include_directories(pxs_faust PUBLIC include PRIVATE src)

if(PXS_FAUST_BUILD_TESTS)
  enable_testing()
  add_executable(pxs_faust_test tests/effects_test.cpp)
  target_link_libraries(pxs_faust_test PRIVATE pxs::faust)
  add_test(NAME pxs_faust COMMAND pxs_faust_test)
endif()
