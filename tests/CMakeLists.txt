# Tests that need no VM: `ctest --test-dir <build> --output-on-failure`.
add_executable(lsm-setup-status-test setup_status.cpp)
target_link_libraries(lsm-setup-status-test PRIVATE lsmcore)
add_test(NAME setup-status COMMAND lsm-setup-status-test)
add_test(NAME setup-e2e COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/setup_e2e.sh $<TARGET_FILE:lsm> ${CMAKE_CURRENT_SOURCE_DIR}/fake-reims-ctl)
