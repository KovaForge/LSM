find_package(PkgConfig)
if(PkgConfig_FOUND)
    pkg_check_modules(GTK4 IMPORTED_TARGET gtk4>=4.6)
endif()
if(NOT GTK4_FOUND)
    if(LSM_LAUNCHER STREQUAL "ON")
        message(FATAL_ERROR "The LSM app needs GTK 4.6 or newer (libgtk-4-dev, gtk4-devel or gtk4).")
    endif()
    message(STATUS "GTK 4.6+ not found: building lsm without the LSM app (lsm-launcher)")
    return()
endif()

add_executable(lsm-launcher main.cpp setup_page.cpp)
# Only GTK 4.6 and GLib 2.72 API (Ubuntu 22.04's), so one build runs on every supported distro.
target_compile_definitions(lsm-launcher PRIVATE
    GDK_VERSION_MIN_REQUIRED=GDK_VERSION_4_6 GDK_VERSION_MAX_ALLOWED=GDK_VERSION_4_6
    GLIB_VERSION_MIN_REQUIRED=GLIB_VERSION_2_72 GLIB_VERSION_MAX_ALLOWED=GLIB_VERSION_2_72)
target_compile_options(lsm-launcher PRIVATE -Wall -Wextra -Werror=deprecated-declarations)
target_link_libraries(lsm-launcher PRIVATE lsmcore PkgConfig::GTK4)

# The full path, so the entry works where the install's bin isn't on the session's PATH (~/.local).
set(LSM_LAUNCHER_EXEC "${CMAKE_INSTALL_FULL_BINDIR}/lsm-launcher")
configure_file(io.github.janoschbl.LSM.desktop.in io.github.janoschbl.LSM.desktop @ONLY)

install(TARGETS lsm-launcher RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.janoschbl.LSM.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES io.github.janoschbl.LSM.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
