cmake_minimum_required(VERSION 3.16)
project(organ CXX)

# C++17 standard
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

# Compiler flags
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -pedantic)
endif()

# Include external dependencies
include(cmake/deps.cmake)

# Include directories
include_directories(${CMAKE_SOURCE_DIR}/include)

# Source files
set(SOURCES
    src/main.cpp
    src/config.cpp
    src/registry.cpp
    src/layout.cpp
    src/sync/protocol.cpp
    src/sync/server.cpp
    src/sync/client.cpp
    src/tui/app.cpp
    src/tui/views.cpp
)

# Executable
add_executable(organ ${SOURCES})

# Link libraries
target_link_libraries(organ
    ftxui::screen
    ftxui::dom
    ftxui::component
    nlohmann_json::nlohmann_json
    tomlplusplus::tomlplusplus
    CURL::libcurl
    OpenSSL::Crypto
    Threads::Threads
)

# Install target (optional)
install(TARGETS organ DESTINATION bin)
