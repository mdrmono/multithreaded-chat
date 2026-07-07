cmake_minimum_required(VERSION 3.14)

project(
  MultithreadedChatServer
  VERSION 1.0
  LANGUAGES C
)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

find_package(Threads REQUIRED)

add_executable(
  server
  src/server.c
)
target_include_directories(server PRIVATE include)
target_link_libraries(server PRIVATE Threads::Threads)
target_compile_definitions(server PRIVATE _POSIX_C_SOURCE=200809L)

add_executable(
  client
  src/client.c
)
target_include_directories(client PRIVATE include)
target_link_libraries(client PRIVATE Threads::Threads)
target_compile_definitions(client PRIVATE _POSIX_C_SOURCE=200809L)

if(CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
  target_compile_options(server PRIVATE -Wall -Wextra -Wpedantic)
  target_compile_options(client PRIVATE -Wall -Wextra -Wpedantic)
endif()
