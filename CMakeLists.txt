cmake_minimum_required(VERSION 3.27)

project(hyprland-virtual-desktops
    DESCRIPTION "Virtual desktop like workspaces"
    # The plugin's version: the only place to change it (default.nix aside).
    VERSION 2.3.0
)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Release")
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON CACHE INTERNAL "")
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

add_compile_options(-Wall -fPIC --no-gnu-unique)

if(CMAKE_EXPORT_COMPILE_COMMANDS)
  set(CMAKE_CXX_STANDARD_INCLUDE_DIRECTORIES
    ${CMAKE_CXX_IMPLICIT_INCLUDE_DIRECTORIES})
endif()

if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_compile_definitions(HYPRLAND_VIRTUAL_DESKTOPS_DEBUG)
else()
    add_compile_options(-O2)
endif()

include_directories(${CMAKE_CURRENT_SOURCE_DIR}/include)
file(GLOB_RECURSE SRC "src/*.cpp")

add_library(hyprland-virtual-desktops SHARED ${SRC})
target_include_directories(hyprland-virtual-desktops PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/include)
target_compile_definitions(hyprland-virtual-desktops PRIVATE
    VD_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    VD_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    VD_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    VD_VERSION="${PROJECT_VERSION}"
)

find_package(PkgConfig REQUIRED)
pkg_check_modules(deps REQUIRED IMPORTED_TARGET
    hyprland
    libdrm
    pixman-1
    re2
)
# Must be the same Lua as Hyprland's (5.5 since Hyprland 0.57): linking another
# version would load a second, incompatible Lua runtime into Hyprland. Distros
# name the package differently, so search like Hyprland's own CMakeLists does
# (minus its "lua<5.6" fallback, which would also accept Lua 5.4).
pkg_search_module(LUA REQUIRED IMPORTED_TARGET lua55 lua5.5 lua-55 lua-5.5 lua>=5.5)
target_link_libraries(hyprland-virtual-desktops PRIVATE rt PkgConfig::deps PkgConfig::LUA)

install(TARGETS hyprland-virtual-desktops)
