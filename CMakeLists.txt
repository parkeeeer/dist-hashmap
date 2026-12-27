cmake_minimum_required(VERSION 3.20)
project(dist-hashmap C CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5) 

include(FetchContent)

FetchContent_Declare(
    xxhash
    GIT_REPOSITORY https://github.com/Cyan4973/xxHash.git
    GIT_TAG v0.8.2
    SOURCE_SUBDIR no_cmake_here
)
FetchContent_MakeAvailable(xxhash)

add_library(xxhash STATIC ${xxhash_SOURCE_DIR}/xxhash.c)
target_include_directories(xxhash PUBLIC ${xxhash_SOURCE_DIR})

add_library(dist_common STATIC src/Topology.cpp)
target_include_directories(dist_common PUBLIC include)
target_link_libraries(dist_common PRIVATE xxhash)


add_library(dist_client INTERFACE)
target_include_directories(dist_client INTERFACE include)
target_link_libraries(dist_client INTERFACE dist_comnmon)
