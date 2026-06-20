cmake_minimum_required(VERSION 3.10)
project(LZ77Compressor)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED True)

set(CMAKE_CXX_FLAGS_RELEASE "-O3 -march=native -DNDEBUG")

add_executable(compressor main.cpp compress.cpp decompress.cpp)