cmake_minimum_required(VERSION 3.20)

project(rt-server
        VERSION 0.1.0
        DESCRIPTION "Real-time battle game server"
        LANGUAGES CXX)

#测试
enable_testing()      

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

add_compile_options(-Wall -Wextra -Wpedantic)

option(RTS_WERROR "Treat warnings as errors" ON)
if(RTS_WERROR)
    add_compile_options(-Werror)
endif()

set(CMAKE_EXPORT_COMPILE_COMMANDS ON) 

find_package(Threads REQUIRED)

#网络层，后续poller.cpp、eventloop.cpp都加到这里
add_library(rts_net STATIC
    src/net/channel.cpp
    src/net/poller.cpp
    src/net/eventloop.cpp
    src/net/socket_util.cpp
    src/net/acceptor.cpp
    src/net/buffer.cpp
    src/net/tcp_connection.cpp
    src/net/tcp_transport.cpp
    src/net/timer_queue.cpp
    src/protocol/codec.cpp
    src/protocol/dispatcher.cpp
    src/core/world.cpp
    src/protocol/snapshot.cpp
    src/game/room.cpp
)
target_include_directories(rts_net PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(rts_net PUBLIC Threads::Threads)

add_executable(rts_server src/main/main.cpp)
target_link_libraries(rts_server PRIVATE rts_net)

#测试
add_executable(test_eventloop tests/unit/test_eventloop.cpp)
target_link_libraries(test_eventloop PRIVATE rts_net)
add_test(NAME eventloop COMMAND test_eventloop)

add_executable(test_buffer tests/unit/test_buffer.cpp)
target_link_libraries(test_buffer PRIVATE rts_net)
add_test(NAME buffer COMMAND test_buffer)

add_executable(test_tcp_connection tests/unit/test_tcp_connection.cpp)
target_link_libraries(test_tcp_connection PRIVATE rts_net)
add_test(NAME tcp_connection COMMAND test_tcp_connection)

add_executable(test_tcp_transport tests/unit/test_tcp_transport.cpp)
target_link_libraries(test_tcp_transport PRIVATE rts_net)
add_test(NAME transport COMMAND test_tcp_transport)

add_executable(test_timer tests/unit/test_timer.cpp)
target_link_libraries(test_timer PRIVATE rts_net)
add_test(NAME timer COMMAND test_timer)

add_executable(test_heartbeat tests/unit/test_heartbeat.cpp)
target_link_libraries(test_heartbeat PRIVATE rts_net)
add_test(NAME heartbeat COMMAND test_heartbeat)

add_executable(test_protocol tests/unit/test_protocol.cpp)
target_link_libraries(test_protocol PRIVATE rts_net)
add_test(NAME protocol COMMAND test_protocol)

add_executable(test_world tests/unit/test_world.cpp)
target_link_libraries(test_world PRIVATE rts_net)
add_test(NAME world COMMAND test_world)

add_executable(test_room tests/unit/test_room.cpp)
target_link_libraries(test_room PRIVATE rts_net)
add_test(NAME room COMMAND test_room)