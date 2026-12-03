find_package(SDL3 REQUIRED CONFIG)
find_package(Threads REQUIRED)

add_executable(lsm
    main.cpp
    provision.cpp
    qmp.cpp
    sdl_presenter.cpp
    streamer.cpp
    util.cpp
)
target_compile_definitions(lsm PRIVATE WSM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_compile_options(lsm PRIVATE -Wall -Wextra)
target_link_libraries(lsm PRIVATE SDL3::SDL3 Threads::Threads)

include(GNUInstallDirs)
install(TARGETS lsm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/src/wsm-guest/ DESTINATION ${CMAKE_INSTALL_DATADIR}/lsm/wsm-guest)
