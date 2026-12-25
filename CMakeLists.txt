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
set(VITA_VERSION "00.11")

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(VITASDK_TARGET_PREFIX "$ENV{VITASDK}/arm-vita-eabi")
find_package(SDL2 REQUIRED
    PATHS "${VITASDK_TARGET_PREFIX}/lib/cmake/SDL2"
    NO_DEFAULT_PATH
)

find_path(SDL2_TTF_INCLUDE_DIR SDL_ttf.h
    PATHS "${VITASDK_TARGET_PREFIX}/include/SDL2"
    NO_DEFAULT_PATH
)
find_library(SDL2_TTF_LIBRARY NAMES SDL2_ttf
    PATHS "${VITASDK_TARGET_PREFIX}/lib"
    NO_DEFAULT_PATH
)
if(NOT SDL2_TTF_INCLUDE_DIR OR NOT SDL2_TTF_LIBRARY)
    message(FATAL_ERROR "VitaSDK SDL2_ttf headers or library were not found.")
endif()

find_path(CURL_INCLUDE_DIR curl/curl.h
    PATHS "${VITASDK_TARGET_PREFIX}/include"
    NO_DEFAULT_PATH
)
foreach(lib CURL_LIBRARY MBEDTLS_LIBRARY MBEDX509_LIBRARY MBEDCRYPTO_LIBRARY ZSTD_LIBRARY)
    unset(${lib})
endforeach()
find_library(CURL_LIBRARY NAMES curl PATHS "${VITASDK_TARGET_PREFIX}/lib" NO_DEFAULT_PATH)
find_library(MBEDTLS_LIBRARY NAMES mbedtls PATHS "${VITASDK_TARGET_PREFIX}/lib" NO_DEFAULT_PATH)
find_library(MBEDX509_LIBRARY NAMES mbedx509 PATHS "${VITASDK_TARGET_PREFIX}/lib" NO_DEFAULT_PATH)
find_library(MBEDCRYPTO_LIBRARY NAMES mbedcrypto PATHS "${VITASDK_TARGET_PREFIX}/lib" NO_DEFAULT_PATH)
find_library(ZSTD_LIBRARY NAMES zstd PATHS "${VITASDK_TARGET_PREFIX}/lib" NO_DEFAULT_PATH)
if(NOT CURL_INCLUDE_DIR OR NOT CURL_LIBRARY OR NOT MBEDTLS_LIBRARY OR NOT MBEDX509_LIBRARY OR NOT MBEDCRYPTO_LIBRARY OR NOT ZSTD_LIBRARY)
    message(FATAL_ERROR "VitaSDK curl-mbedtls dependencies were not found. Install curl-mbedtls.")
endif()

set(VITA_CA_BUNDLE "${CMAKE_BINARY_DIR}/cacert.pem")
file(DOWNLOAD "https://curl.se/ca/cacert.pem" "${VITA_CA_BUNDLE}"
    TLS_VERIFY ON
    STATUS VITA_CA_DOWNLOAD_STATUS
)
list(GET VITA_CA_DOWNLOAD_STATUS 0 VITA_CA_DOWNLOAD_CODE)
if(NOT VITA_CA_DOWNLOAD_CODE EQUAL 0)
    message(FATAL_ERROR "Could not download the Mozilla CA bundle for HTTPS: ${VITA_CA_DOWNLOAD_STATUS}")
endif()

find_file(VITA_FONT_FILE DejaVuSans.ttf
    PATHS /usr/share/fonts/truetype/dejavu
    NO_DEFAULT_PATH
    NO_CMAKE_FIND_ROOT_PATH
)
if(NOT VITA_FONT_FILE)
    message(FATAL_ERROR "DejaVuSans.ttf not found. Install fonts-dejavu-core.")
endif()

add_executable(navalstrike
    src/main.cpp
    src/network.cpp
)

target_include_directories(navalstrike PRIVATE "${SDL2_TTF_INCLUDE_DIR}" "${CURL_INCLUDE_DIR}")

target_link_options(navalstrike PRIVATE "-Wl,--wrap=fcntl")

target_compile_options(navalstrike PRIVATE
    -Wall
    -Wextra
    -Wpedantic
)

target_link_libraries(navalstrike PRIVATE
    SDL2::SDL2
    "${SDL2_TTF_LIBRARY}"
    SceTouch_stub
    SceNet_stub
    SceNetCtl_stub
    SceSysmodule_stub
    "${CURL_LIBRARY}"
    "${MBEDTLS_LIBRARY}"
    "${MBEDX509_LIBRARY}"
    "${MBEDCRYPTO_LIBRARY}"
    "${ZSTD_LIBRARY}"
    freetype
    harfbuzz
    png
    z
    bz2
    -Wl,--whole-archive
    pthread
    -Wl,--no-whole-archive
)

vita_create_self(eboot.bin navalstrike)

vita_create_vpk(NavalStrikeVita.vpk ${VITA_TITLEID} eboot.bin
    VERSION ${VITA_VERSION}
    NAME "${VITA_APP_NAME}"
    FILE ${VITA_FONT_FILE} assets/DejaVuSans.ttf ${VITA_CA_BUNDLE} assets/cacert.pem
)
