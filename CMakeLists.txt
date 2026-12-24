cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
    if(DEFINED ENV{VITASDK})
        set(CMAKE_TOOLCHAIN_FILE "$ENV{VITASDK}/share/vita.toolchain.cmake"
            CACHE PATH "VitaSDK toolchain file")
    else()
        message(FATAL_ERROR "Set VITASDK and use the VitaSDK toolchain.")
    endif()
endif()

project(NavalStrikeVita LANGUAGES C CXX)

if(NOT DEFINED ENV{VITASDK})
    message(FATAL_ERROR "VITASDK environment variable is required.")
endif()

include("$ENV{VITASDK}/share/vita.cmake" REQUIRED)

set(VITA_TITLEID "STEX00001")
set(VITA_APP_NAME "Naval Strike Vita")
set(VITA_VERSION "00.10")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(SDL2 REQUIRED)

add_executable(navalstrike
    src/main.cpp
)

target_compile_options(navalstrike PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(navalstrike PRIVATE
    SDL2::SDL2
)

vita_create_self(eboot.bin navalstrike)

vita_create_vpk(NavalStrikeVita.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME "${VITA_APP_NAME}"
)
