cmake_minimum_required(VERSION 3.22)

project(gputemps LANGUAGES C CXX)

include(GNUInstallDirs)
find_package(PkgConfig REQUIRED)

find_path(NVML_INCLUDE_DIR nvml.h REQUIRED)
find_library(NVML_LIBRARY nvidia-ml REQUIRED)
pkg_check_modules(LIBPCI REQUIRED IMPORTED_TARGET libpci)
pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

add_executable(gputemps gputemps.c)
target_include_directories(gputemps PRIVATE ${NVML_INCLUDE_DIR})
target_link_libraries(gputemps PRIVATE ${NVML_LIBRARY} PkgConfig::LIBPCI)

add_executable(gputempsd daemon/gputempsd.c)
target_link_libraries(gputempsd PRIVATE PkgConfig::SYSTEMD)
target_compile_options(gputempsd PRIVATE -Wall -Wextra -Wpedantic -Werror)
target_compile_definitions(
    gputempsd
    PRIVATE GPUTEMPS_DEFAULT_COLLECTOR="${CMAKE_INSTALL_FULL_BINDIR}/gputemps"
)

install(TARGETS gputemps DESTINATION ${CMAKE_INSTALL_BINDIR})
install(TARGETS gputempsd DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})

set(
    GPUTEMPS_DAEMON_PATH
    "${CMAKE_INSTALL_FULL_LIBEXECDIR}/gputempsd"
)
configure_file(
    systemd/gputempsd.service.in
    ${CMAKE_CURRENT_BINARY_DIR}/gputempsd.service
    @ONLY
)
set(
    GPUTEMPS_SYSTEMD_UNIT_DIR
    "/etc/systemd/system"
    CACHE PATH
    "Directory used by the gputemps systemd unit"
)
set(
    GPUTEMPS_DBUS_POLICY_DIR
    "/etc/dbus-1/system.d"
    CACHE PATH
    "Directory used by the gputemps D-Bus policy"
)
install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/gputempsd.service
    DESTINATION ${GPUTEMPS_SYSTEMD_UNIT_DIR}
)
install(
    FILES dbus/org.feliupol.GpuTemps.conf
    DESTINATION ${GPUTEMPS_DBUS_POLICY_DIR}
)

option(GPUTEMPS_BUILD_KDE_PLUGIN "Build the Plasma System Monitor plugin" ON)

if(GPUTEMPS_BUILD_KDE_PLUGIN)
    set(CMAKE_AUTOMOC ON)

    find_package(ECM 6.8 REQUIRED NO_MODULE)
    list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH})

    find_package(Qt6 6.7 REQUIRED COMPONENTS Core DBus)
    find_package(KF6 6.8 REQUIRED COMPONENTS CoreAddons)
    find_package(KSysGuard 6.2 REQUIRED)

    find_program(QTPATHS_EXECUTABLE NAMES qtpaths6 qtpaths REQUIRED)
    execute_process(
        COMMAND ${QTPATHS_EXECUTABLE} --plugin-dir
        OUTPUT_VARIABLE GPUTEMPS_QT_PLUGIN_DIR
        OUTPUT_STRIP_TRAILING_WHITESPACE
        COMMAND_ERROR_IS_FATAL ANY
    )
    set(
        GPUTEMPS_KSYSTEMSTATS_PLUGIN_DIR
        "${GPUTEMPS_QT_PLUGIN_DIR}/ksystemstats"
        CACHE PATH
        "Directory used by ksystemstats plugins"
    )

    add_library(ksystemstats_plugin_gputemps MODULE
        kde/ksystemstats/GpuTempsPlugin.cpp
        kde/ksystemstats/GpuTempsPlugin.h
    )
    target_link_libraries(
        ksystemstats_plugin_gputemps
        PRIVATE
            Qt6::Core
            Qt6::DBus
            KF6::CoreAddons
            KSysGuard::SystemStats
    )
    target_compile_options(
        ksystemstats_plugin_gputemps
        PRIVATE
            -Wall
            -Wextra
            -Wpedantic
            -Werror
    )

    install(
        TARGETS ksystemstats_plugin_gputemps
        DESTINATION ${GPUTEMPS_KSYSTEMSTATS_PLUGIN_DIR}
    )
endif()
