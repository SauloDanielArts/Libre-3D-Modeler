# Builds the copies of pixman and tinyxml2 in third_party/ and installs them like system libraries.
cmake_minimum_required(VERSION 4.1)
project(vendored C CXX ASM)

set(REPO_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../../.." CACHE PATH "repository root")

add_subdirectory(${REPO_DIR}/third_party/pixman pixman)
install(TARGETS pixman ARCHIVE DESTINATION lib)
install(FILES ${REPO_DIR}/third_party/pixman/pixman/pixman.h ${CMAKE_CURRENT_BINARY_DIR}/pixman/pixman-version.h DESTINATION include/pixman-1)

set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
add_subdirectory(${REPO_DIR}/third_party/tinyxml2 tinyxml2)
