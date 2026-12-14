cmake_minimum_required(VERSION 3.22.1)
project(zero_engine LANGUAGES CXX)

add_library(zero_engine SHARED
    zero_engine.cpp
)

find_library(log-lib log)
find_library(gles-lib GLESv2)

target_compile_features(zero_engine PRIVATE cxx_std_17)
target_link_libraries(zero_engine
    ${gles-lib}
    ${log-lib}
)
