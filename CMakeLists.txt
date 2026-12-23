cmake_minimum_required(VERSION 3.15)
project(glowget VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(CURL REQUIRED)

option(GLOWGET_BUILD_CLI "Build the glowget CLI executable" ON)

# --- Library ---
add_library(glowget_lib STATIC src/glowget.cpp)
set_target_properties(glowget_lib PROPERTIES OUTPUT_NAME glowget)
target_include_directories(glowget_lib PUBLIC
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
target_link_libraries(glowget_lib PUBLIC CURL::libcurl)
target_compile_features(glowget_lib PUBLIC cxx_std_17)
add_library(glowget::glowget ALIAS glowget_lib)

# --- CLI ---
if(GLOWGET_BUILD_CLI)
    add_executable(glowget cli/main.cpp)
    target_link_libraries(glowget PRIVATE glowget_lib)
endif()

# --- Install ---
include(GNUInstallDirs)

install(TARGETS glowget_lib
    EXPORT glowgetTargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)
if(GLOWGET_BUILD_CLI)
    install(TARGETS glowget RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
install(DIRECTORY include/glowget DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
install(EXPORT glowgetTargets
    FILE glowgetTargets.cmake
    NAMESPACE glowget::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/glowget
)