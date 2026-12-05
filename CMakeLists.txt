cmake_minimum_required(VERSION 3.20)

project(TheX
        VERSION 0.1.0
        LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(thex_ipc STATIC
        src/ipc/message.cpp
        src/ipc/message_queue.cpp
)
find_package(Threads REQUIRED)
target_link_libraries(thex_ipc PUBLIC Threads::Threads)

target_include_directories(thex_ipc
        PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)

target_compile_options(thex_ipc
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)