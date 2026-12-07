cmake_minimum_required(VERSION 3.16)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE)
  if(DEFINED ENV{DEVKITPRO})
    set(CMAKE_TOOLCHAIN_FILE "$ENV{DEVKITPRO}/wut/share/wut.toolchain.cmake" CACHE PATH "toolchain file")
  else()
    message(FATAL_ERROR "Please define DEVKITPRO to build for Nintendo Wii U.")
  endif()
endif()

project(ReinoDeBolsillo LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -O2 -Wall -Wextra -Wno-unused-parameter -fno-exceptions -fno-rtti")

add_executable(${PROJECT_NAME}
  src/main.cpp
)

target_include_directories(${PROJECT_NAME} PRIVATE
  "${CMAKE_CURRENT_SOURCE_DIR}/../native_shared"
)

target_link_libraries(${PROJECT_NAME} PRIVATE
  m
)

wut_create_rpx(${PROJECT_NAME})

if(COMMAND wut_create_wuhb)
  wut_create_wuhb(${PROJECT_NAME}
    NAME "Reino de Bolsillo"
    SHORTNAME "Reino"
    AUTHOR "MEDIEVAL-VITA"
    ICON "${CMAKE_CURRENT_SOURCE_DIR}/icon.png"
  )
else()
  find_program(WUHBT_EXE wuhbtool PATHS "$ENV{DEVKITPRO}/tools/bin" NO_DEFAULT_PATH)
  if(NOT WUHBT_EXE)
    find_program(WUHBT_EXE wuhbtool)
  endif()
  if(WUHBT_EXE)
    add_custom_command(TARGET ${PROJECT_NAME} POST_BUILD
      COMMAND "${WUHBT_EXE}"
        "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.rpx"
        "${CMAKE_CURRENT_BINARY_DIR}/${PROJECT_NAME}.wuhb"
        --name="Reino de Bolsillo"
        --short-name="Reino"
        --author="MEDIEVAL-VITA"
        --icon="${CMAKE_CURRENT_SOURCE_DIR}/icon.png"
      COMMENT "Packaging ReinoDeBolsillo.wuhb for Wii U Aroma"
    )
  endif()
endif()
