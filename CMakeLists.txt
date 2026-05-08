cmake_minimum_required(VERSION 3.16)
project(gameboy_emu CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/W4 /permissive-)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_executable(gameboy_emu
    src/main.cpp
    src/cpu.cpp
    src/mmu.cpp
)

target_include_directories(gameboy_emu PRIVATE include)
