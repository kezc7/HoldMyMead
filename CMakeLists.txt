cmake_minimum_required(VERSION 3.24)

set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>DLL")

project(
    HoldMyMead
    VERSION 1.0.0
    DESCRIPTION "Keeps followers, summons, and bystanders out of Skyrim brawls and sparring duels"
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(spdlog CONFIG REQUIRED)
find_package(CommonLibSSE CONFIG REQUIRED)

add_commonlibsse_plugin(
    HoldMyMead
    AUTHOR "KezC7"
    VERSION ${PROJECT_VERSION}
    USE_ADDRESS_LIBRARY
    SOURCES
        src/main.cpp
        src/BrawlGuard.cpp
)

target_precompile_headers(HoldMyMead PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/PCH.h")
target_include_directories(HoldMyMead PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
target_link_libraries(HoldMyMead PRIVATE spdlog::spdlog)
target_compile_definitions(HoldMyMead PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_compile_options(
    HoldMyMead
    PRIVATE
        /utf-8
        /EHsc
        /Zc:preprocessor
        /permissive-
        /bigobj
        /W4
        $<$<CONFIG:Release>:/Zi>
)
target_link_options(HoldMyMead PRIVATE $<$<CONFIG:Release>:/DEBUG:FULL /OPT:REF /OPT:ICF>)
