find_package(SDL3 REQUIRED CONFIG)
find_package(Threads REQUIRED)

set(LSM_BUILD_VERSION "${PROJECT_VERSION}-dev" CACHE STRING "Version string that lsm --version prints")

# What `lsm` and the launcher share: the app library, desktop integration, and small helpers.
add_library(lsmcore STATIC
    desktop.cpp
    library.cpp
    qmp.cpp
    util.cpp
)
target_include_directories(lsmcore PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(lsmcore PUBLIC LSM_SOURCE_DIR="${PROJECT_SOURCE_DIR}" LSM_VERSION="${LSM_BUILD_VERSION}")
target_compile_options(lsmcore PRIVATE -Wall -Wextra)
target_link_libraries(lsmcore PUBLIC Threads::Threads)

add_executable(lsm
    main.cpp
    provision.cpp
    sdl_presenter.cpp
    streamer.cpp
)
target_compile_options(lsm PRIVATE -Wall -Wextra)
target_link_libraries(lsm PRIVATE lsmcore SDL3::SDL3)

include(GNUInstallDirs)
install(TARGETS lsm RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(DIRECTORY ${PROJECT_SOURCE_DIR}/src/lsm-guest/ DESTINATION ${CMAKE_INSTALL_DATADIR}/lsm/lsm-guest)
install(FILES ${PROJECT_SOURCE_DIR}/assets/branding/lsm-mac.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
