cmake_minimum_required(VERSION 3.14)
project(rts_lin_test LANGUAGES C)

include(FetchContent)

FetchContent_Declare(
    Unity
    GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
    GIT_TAG v2.6.1
    GIT_SHALLOW TRUE
)
FetchContent_MakeAvailable(Unity)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(RTS_LIN_ROOT "${CMAKE_CURRENT_LIST_DIR}/..")

add_executable(test_lin_master
    test_rts_lin_master.c
    "${RTS_LIN_ROOT}/rts_lin.c"
)

target_include_directories(test_lin_master PRIVATE "${RTS_LIN_ROOT}")
target_link_libraries(test_lin_master PRIVATE unity)
target_compile_definitions(test_lin_master PRIVATE
    CONFIG_RTS_LIN_ENABLE=1
    CONFIG_RTS_LIN_NODE_MASTER=1
    CONFIG_RTS_LIN_NODE_SLAVE=0
    CONFIG_RTS_LIN_MAX_PAYLOAD_LEN=8
    CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS=25
    CONFIG_RTS_LIN_BAUDRATE=19200
)

enable_testing()
add_test(NAME test_lin_master COMMAND test_lin_master)

add_executable(test_rts_lin_slave
    test_rts_lin_slave.c
    "${RTS_LIN_ROOT}/rts_lin.c"
)

target_include_directories(test_rts_lin_slave PRIVATE "${RTS_LIN_ROOT}")
target_link_libraries(test_rts_lin_slave PRIVATE unity)
target_compile_definitions(test_rts_lin_slave PRIVATE
    CONFIG_RTS_LIN_ENABLE=1
    CONFIG_RTS_LIN_NODE_MASTER=0
    CONFIG_RTS_LIN_NODE_SLAVE=1
    CONFIG_RTS_LIN_MAX_PAYLOAD_LEN=8
    CONFIG_RTS_LIN_MASTER_SCHEDULE_INTERVAL_MS=25
    CONFIG_RTS_LIN_BAUDRATE=19200
)

add_test(NAME test_lin_slave COMMAND test_rts_lin_slave)
