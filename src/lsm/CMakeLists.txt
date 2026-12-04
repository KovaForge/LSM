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
set(LSM_BUILD_VERSION "${PROJECT_VERSION}-dev" CACHE STRING "Version string that lsm --version prints")
target_compile_definitions(lsm PRIVATE LSM_SOURCE_DIR="${PROJECT_SOURCE_DIR}" LSM_VERSION="${LSM_BUILD_VERSION}")
target_compile_options(lsm PRIVATE -Wall -Wextra)
target_link_libraries(lsm PRIVATE SDL3::SDL3 Threads::Threads)

include(GNUInstallDirs)
install(TARGETS lsm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/src/lsm-guest/ DESTINATION ${CMAKE_INSTALL_DATADIR}/lsm/lsm-guest)
install(FILES ${PROJECT_SOURCE_DIR}/assets/branding/lsm-mac.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
