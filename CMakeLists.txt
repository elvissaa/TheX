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
option(THEX_SANITIZE_ADDRESS "Build with AddressSanitizer + UBSan" OFF)

# Must come BEFORE the targets, otherwise the flags are not applied to them.
if(THEX_SANITIZE_THREAD)
    add_compile_options(-fsanitize=thread -g)
    add_link_options(-fsanitize=thread)
endif()
if(THEX_SANITIZE_ADDRESS)
    add_compile_options(-fsanitize=address,undefined -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address,undefined)
endif()

find_package(Threads REQUIRED)

# JSON library: use the installed one if there is one, otherwise download it
# (needs internet on the first configure).
find_package(nlohmann_json 3.11 QUIET)
if(NOT nlohmann_json_FOUND)
    if(POLICY CMP0135)
        cmake_policy(SET CMP0135 NEW)
    endif()
    include(FetchContent)
    FetchContent_Declare(json
            URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    )
    FetchContent_MakeAvailable(json)
endif()

function(thex_warnings target)
    target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
endfunction()

# --- ipc: messages, queues, router -------------------------------------------
add_library(thex_ipc STATIC
        src/ipc/message.cpp
        src/ipc/message_queue.cpp
        src/ipc/router.cpp
)
target_include_directories(thex_ipc PUBLIC ${PROJECT_SOURCE_DIR}/include)
target_link_libraries(thex_ipc PUBLIC Threads::Threads)
thex_warnings(thex_ipc)

# --- core: Service base class and Gateway ------------------------------------
add_library(thex_core STATIC
        src/core/service.cpp
        src/core/gateway.cpp
)
target_link_libraries(thex_core PUBLIC thex_ipc nlohmann_json::nlohmann_json)
thex_warnings(thex_core)

# --- hardware monitor (reads /proc, Linux only) ------------------------------
add_library(thex_hardware STATIC
        src/hardware/proc_parser.cpp
        src/hardware/hardware_monitor_service.cpp
)
target_link_libraries(thex_hardware PUBLIC thex_core)
thex_warnings(thex_hardware)

# --- cache simulation --------------------------------------------------------
add_library(thex_simulation STATIC
        src/simulation/cache_simulator.cpp
        src/simulation/simulation_service.cpp
)
target_link_libraries(thex_simulation PUBLIC thex_core)
thex_warnings(thex_simulation)

# --- MCP server --------------------------------------------------------------
add_library(thex_mcp STATIC
        src/mcp/tool_catalog.cpp
        src/mcp/mcp_server.cpp
)
target_link_libraries(thex_mcp PUBLIC thex_core)
thex_warnings(thex_mcp)

add_executable(thex_mcp_server apps/thex_mcp/main.cpp)
target_link_libraries(thex_mcp_server PRIVATE thex_mcp thex_hardware thex_simulation)
thex_warnings(thex_mcp_server)

if(THEX_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
