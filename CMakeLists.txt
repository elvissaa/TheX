cmake_minimum_required(VERSION 3.20)

project(TheX
        VERSION 0.1.0
        LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(THEX_BUILD_TESTS "Build tests" ON)
option(THEX_SANITIZE_THREAD "Build with ThreadSanitizer" OFF)

if(THEX_SANITIZE_THREAD)
    add_compile_options(-fsanitize=thread -g)
    add_link_options(-fsanitize=thread)
endif()

find_package(Threads REQUIRED)

add_library(thex_ipc STATIC
        src/ipc/message.cpp
        src/ipc/message_queue.cpp
        src/ipc/router.cpp
)

target_include_directories(thex_ipc
        PUBLIC
        ${PROJECT_SOURCE_DIR}/include
)

target_link_libraries(thex_ipc PUBLIC Threads::Threads)

target_compile_options(thex_ipc
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

add_library(thex_core STATIC
        src/core/service.cpp
)

target_link_libraries(thex_core PUBLIC thex_ipc)

target_compile_options(thex_core
        PRIVATE
        -Wall
        -Wextra
        -Wpedantic
)

if(THEX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()