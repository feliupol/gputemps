cmake_minimum_required(VERSION 3.22)

project(gputemps LANGUAGES C)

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
    PRIVATE GPUTEMPS_DEFAULT_COLLECTOR="${CMAKE_INSTALL_FULL_LIBEXECDIR}/gputemps"
)

install(TARGETS gputemps DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
install(TARGETS gputempsd DESTINATION ${CMAKE_INSTALL_LIBEXECDIR})
