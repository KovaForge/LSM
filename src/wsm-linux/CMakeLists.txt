find_package(SDL3 REQUIRED CONFIG)
find_package(Threads REQUIRED)

add_executable(wsm
    main.cpp
    provision.cpp
    qmp.cpp
    sdl_presenter.cpp
    streamer.cpp
    util.cpp
)
target_compile_definitions(wsm PRIVATE WSM_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
target_compile_options(wsm PRIVATE -Wall -Wextra)
target_link_libraries(wsm PRIVATE SDL3::SDL3 Threads::Threads)

include(GNUInstallDirs)
install(TARGETS wsm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/src/wsm-guest/ DESTINATION ${CMAKE_INSTALL_DATADIR}/wsm/wsm-guest)
