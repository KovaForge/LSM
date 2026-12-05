# Tests that need no VM: `ctest --test-dir <build> --output-on-failure`.
add_executable(lsm-input-commands-test input_commands.cpp)
target_compile_options(lsm-input-commands-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-input-commands-test PRIVATE lsmcore)
add_test(NAME input-commands COMMAND lsm-input-commands-test)

add_executable(lsm-qmp-socket-test qmp_socket.cpp)
target_compile_options(lsm-qmp-socket-test PRIVATE -Wall -Wextra)
target_link_libraries(lsm-qmp-socket-test PRIVATE lsmcore)
add_test(NAME qmp-socket COMMAND lsm-qmp-socket-test)

add_executable(lsm-setup-status-test setup_status.cpp)
target_link_libraries(lsm-setup-status-test PRIVATE lsmcore)
add_test(NAME setup-status COMMAND lsm-setup-status-test)
add_test(NAME setup-e2e COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/setup_e2e.sh $<TARGET_FILE:lsm> ${CMAKE_CURRENT_SOURCE_DIR}/fake-reims-ctl)

add_executable(lsm-window-scene-test window_scene.cpp)
target_include_directories(lsm-window-scene-test PRIVATE ${PROJECT_SOURCE_DIR}/src/lsm)
add_test(NAME window-scene COMMAND lsm-window-scene-test)

add_executable(lsm-capture-frame-test capture_frame.cpp)
target_link_libraries(lsm-capture-frame-test PRIVATE lsm-capture-frame)
add_test(NAME capture-frame COMMAND lsm-capture-frame-test)
