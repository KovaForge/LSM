# Unit tests for code that needs no VM: `ctest --test-dir <build> --output-on-failure`.
find_package(Threads REQUIRED)
add_executable(lsm-input-commands-test input_commands.cpp
    ${PROJECT_SOURCE_DIR}/src/lsm/qmp.cpp ${PROJECT_SOURCE_DIR}/src/lsm/util.cpp)
target_include_directories(lsm-input-commands-test PRIVATE ${PROJECT_SOURCE_DIR}/src/lsm)
target_compile_options(lsm-input-commands-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-input-commands-test PRIVATE Threads::Threads)
add_test(NAME input-commands COMMAND lsm-input-commands-test)

add_executable(lsm-qmp-socket-test qmp_socket.cpp ${PROJECT_SOURCE_DIR}/src/lsm/util.cpp)
target_include_directories(lsm-qmp-socket-test PRIVATE ${PROJECT_SOURCE_DIR}/src/lsm)
target_compile_options(lsm-qmp-socket-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-qmp-socket-test PRIVATE Threads::Threads)
add_test(NAME qmp-socket COMMAND lsm-qmp-socket-test)
