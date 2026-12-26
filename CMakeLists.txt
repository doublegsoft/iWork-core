##########################################
##    ▄▄▄▄  ▄▄▄  ▄▄▄▄                   ##
## ▀▀ ▀███  ███  ███▀            ▄▄     ##
## ██  ███  ███  ███ ▄███▄ ████▄ ██ ▄█▀ ##
## ██  ███▄▄███▄▄███ ██ ██ ██ ▀▀ ████   ##
## ██▄  ▀████▀████▀  ▀███▀ ██    ██ ▀█▄ ##
##########################################
cmake_minimum_required(VERSION 3.16)

project(iw-core LANGUAGES C CXX)

set(CMAKE_C_STANDARD 11)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if (WIN32)
  set(PLATFORM "windows")
elseif (APPLE)
  set(PLATFORM "darwin")
elseif (UNIX)
  add_definitions(-D_POSIX_C_SOURCE=200809L)
  set(PLATFORM "linux")
endif()

set(BUILD "build/${PLATFORM}")

option(IW_CORE_BUILD_TESTS "Build iw-core unit tests" ON)

################################################################################
##                                                                            ##
##                                   iw-core                                  ##
##                                                                            ##
################################################################################

file(GLOB_RECURSE IW_CORE_SOURCES CONFIGURE_DEPENDS
  "${CMAKE_CURRENT_SOURCE_DIR}/src/*.c"
  "${CMAKE_CURRENT_SOURCE_DIR}/gen/*.c"
)

add_library(iw-core STATIC ${IW_CORE_SOURCES})

################################################################################
##                                                                            ##
##                                    tests                                   ##
##                                                                            ##
################################################################################

add_executable(iw-project-test test/iw_project_test.c)

target_include_directories(iw-project-test
  PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(iw-project-test PRIVATE
  iw-core
)

add_executable(iw-markdown-test test/iw_markdown_test.c)

target_include_directories(iw-markdown-test
  PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(iw-markdown-test PRIVATE
  iw-core
)

add_executable(iw-build-test test/iw_build_test.c)

target_include_directories(iw-build-test
  PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(iw-build-test PRIVATE
  iw-core
)

add_executable(iw-source-test test/iw_source_test.c)

target_include_directories(iw-source-test
  PUBLIC
  "${CMAKE_CURRENT_SOURCE_DIR}/src"
)

target_link_libraries(iw-source-test PRIVATE
  iw-core
)

