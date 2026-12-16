# giflib has no CMake build: this one compiles the library only.
cmake_minimum_required(VERSION 3.16)
project(giflib C)

set(GIFLIB_SRC "" CACHE PATH "giflib source folder")

add_library(gif STATIC
  ${GIFLIB_SRC}/dgif_lib.c
  ${GIFLIB_SRC}/egif_lib.c
  ${GIFLIB_SRC}/gifalloc.c
  ${GIFLIB_SRC}/gif_err.c
  ${GIFLIB_SRC}/gif_font.c
  ${GIFLIB_SRC}/gif_hash.c
  ${GIFLIB_SRC}/openbsd-reallocarray.c
  ${GIFLIB_SRC}/quantize.c)
target_include_directories(gif PRIVATE ${GIFLIB_SRC})

install(TARGETS gif ARCHIVE DESTINATION lib)
install(FILES ${GIFLIB_SRC}/gif_lib.h DESTINATION include)
