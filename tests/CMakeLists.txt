# Unit tests for code that needs no VM: `ctest --test-dir <build> --output-on-failure`.
add_executable(lsm-input-commands-test input_commands.cpp)
target_compile_options(lsm-input-commands-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-input-commands-test PRIVATE lsmcore)
add_test(NAME input-commands COMMAND lsm-input-commands-test)

add_executable(lsm-qmp-socket-test qmp_socket.cpp)
target_compile_options(lsm-qmp-socket-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-qmp-socket-test PRIVATE lsmcore)
add_test(NAME qmp-socket COMMAND lsm-qmp-socket-test)
