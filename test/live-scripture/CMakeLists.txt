# Standalone: cmake -S test/live-scripture -B build_scripture -DCMAKE_PREFIX_PATH=<Qt6>
cmake_minimum_required(VERSION 3.28)
project(live-scripture-test CXX)
set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Core)
add_executable(scripture-test main.cpp ../../frontend/live/PhraseIndex.cpp ../../frontend/live/ScriptureLibrary.cpp
	       ../../frontend/live/SpokenReferences.cpp)
target_include_directories(scripture-test PRIVATE ../../frontend)
target_compile_options(scripture-test PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8 /Zc:__cplusplus /permissive->)
target_link_libraries(scripture-test PRIVATE Qt6::Core)
target_compile_definitions(scripture-test PRIVATE BIBLES="${CMAKE_CURRENT_SOURCE_DIR}/../../frontend/data/bibles")
