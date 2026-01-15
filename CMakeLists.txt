cmake_minimum_required(VERSION 3.15)
project(MarketDataFeedHandler LANGUAGES CXX)


set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra -Wpedantic")
set(CMAKE_CXX_FLAGS_RELEASE "${CMAKE_CXX_FLAGS_RELEASE} -O3 -march=native -DNDEBUG")
set(CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG} -g -O0 -DDEBUG")

# Default to Release build
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

include_directories(${PROJECT_SOURCE_DIR}/include)

# Server executable - Exchange Simulator
set(SERVER_SOURCES
    src/server/exchange_simulator.cpp
    src/server/tick_generator.cpp
    src/server/client_manager.cpp
    src/server/main.cpp
)

add_executable(exchange_simulator ${SERVER_SOURCES})

# Client executable - Feed Handler
set(CLIENT_SOURCES
    src/client/feed_handler.cpp
    src/client/socket.cpp
    src/client/main.cpp
)

add_executable(feed_handler ${CLIENT_SOURCES})

# for test
add_executable(client_test src/client/socket.cpp
    src/client/client_test_main.cpp
)


# print build configuration used
message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "C++ Compiler: ${CMAKE_CXX_COMPILER}")
message(STATUS "C++ Flags: ${CMAKE_CXX_FLAGS}")
message(STATUS "C++ Release Flags: ${CMAKE_CXX_FLAGS_RELEASE}")
message(STATUS "C++ Debug Flags: ${CMAKE_CXX_FLAGS_DEBUG}")
