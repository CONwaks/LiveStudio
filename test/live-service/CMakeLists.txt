# Standalone: cmake -S test/live-service -B build_service -DCMAKE_PREFIX_PATH=<Qt6>
cmake_minimum_required(VERSION 3.28)
project(live-service-test CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)
find_package(Qt6 REQUIRED COMPONENTS Core)
set(_live ../../frontend/live)
add_executable(
  service-test
  main.cpp
  ${_live}/PhraseIndex.cpp
  ${_live}/PhraseSplitter.cpp
  ${_live}/ServiceTimer.cpp
  ${_live}/ServiceTimer.hpp
  ${_live}/SongLibrary.cpp
  ${_live}/Transcript.cpp
)
target_include_directories(service-test PRIVATE ../../frontend)
target_compile_definitions(
  service-test
  PRIVATE SONGS="${CMAKE_CURRENT_SOURCE_DIR}/../../frontend/data/songs/library.json"
)
target_compile_options(service-test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8 /Zc:__cplusplus /permissive->)
target_link_libraries(service-test PRIVATE Qt6::Core)
