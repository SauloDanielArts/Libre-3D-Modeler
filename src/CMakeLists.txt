# Aseprite     | Copyright (C) 2001-2016  David Capello
# LibreSprite  | Copyright (C) 2021-2026  LibreSprite contributors

######################################################################
# Common definitions for all Aseprite libraries/projects

add_definitions(-DHAVE_CONFIG_H)

if(ENABLE_MEMLEAK)
  add_definitions(-DMEMLEAK)
endif()

######################################################################
# Compiler-specific flags

if(MSVC)
  # Do not link with libcmt.lib (to avoid duplicated symbols with msvcrtd.lib)
  if(CMAKE_BUILD_TYPE STREQUAL Debug)
    set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} /NODEFAULTLIB:LIBCMT")
  endif()

  add_definitions(-D_SCL_SECURE_NO_WARNINGS)
endif(MSVC)

# Directories where .h files can be found
include_directories(. .. ../third_party ../third_party/observable)

if((UNIX AND NOT APPLE) OR (WIN32 AND NOT MSVC))
  set(KEEP_INJECTIONS_BEGIN "-Wl,--whole-archive")
  set(KEEP_INJECTIONS_END "-Wl,--no-whole-archive")
endif()

if(APPLE)
  set(KEEP_INJECTIONS_BEGIN "-all_load")
  set(KEEP_INJECTIONS_END "")
endif()

if(MSVC)
  set(KEEP_INJECTIONS_BEGIN "-WHOLEARCHIVE:$<TARGET_FILE:app-lib> -WHOLEARCHIVE:$<TARGET_FILE:delta>")
  set(KEEP_INJECTIONS_END "")
endif()

######################################################################
# Warning flags

if(MSVC)
else()
  set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wno-switch")
endif()

######################################################################
# pthread

if (CMAKE_USE_PTHREADS_INIT)
  list(APPEND PLATFORM_LIBS ${CMAKE_THREAD_LIBS_INIT})
endif()

######################################################################
# Aseprite Libraries (in preferred order to be built)

# Disable clip examples
set(CLIP_EXAMPLES OFF CACHE BOOL "Compile clip examples")
set(CLIP_TESTS OFF CACHE BOOL "Compile clip tests")
add_subdirectory(clip)

# Disable undo tests
set(UNDO_TESTS OFF CACHE BOOL "Compile undo tests")
add_subdirectory(undo)

# Our base library
add_subdirectory(base)

# Directory where base/config.h file is located
include_directories(${BASE_INCLUDE_DIR})

# The "gen" tool runs at build time. A cross build (Android) gets one built for the host.
if(L3D_HOST_GEN)
  set(L3D_GEN ${L3D_HOST_GEN})
  set(L3D_GEN_DEP)
else()
  add_subdirectory(gen)
  set(L3D_GEN ${CMAKE_BINARY_DIR}/bin/gen)
  set(L3D_GEN_DEP gen)
endif()
add_subdirectory(app)
if (NOT GEN_ONLY)
add_subdirectory(cfg)
add_subdirectory(css)
add_subdirectory(doc)
add_subdirectory(filters)
add_subdirectory(fixmath)
add_subdirectory(flic)
add_subdirectory(gfx)
add_subdirectory(model3d)
add_subdirectory(render)
add_subdirectory(she)
add_subdirectory(ui)
endif()

######################################################################
# Copy data/ directory target

file(GLOB_RECURSE src_data_files
  RELATIVE ${CMAKE_SOURCE_DIR}/data/ "${CMAKE_SOURCE_DIR}/data/*.*")
foreach(fn ${src_data_files})
  add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/bin/data/${fn}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_SOURCE_DIR}/data/${fn} ${CMAKE_BINARY_DIR}/bin/data/${fn}
    MAIN_DEPENDENCY ${CMAKE_SOURCE_DIR}/data/${fn})
  list(APPEND out_data_files ${CMAKE_BINARY_DIR}/bin/data/${fn})
endforeach()

add_custom_target(copy_data DEPENDS ${out_data_files})

######################################################################
# Aseprite application
if (NOT GEN_ONLY)
if(WIN32)
  set(win32_resources
    main/resources_win32.rc
    main/settings.manifest)
endif()

if(ANDROID)
  # The Java activity loads the program as libmain.so
  add_library(libre3dmodeler SHARED main/main.cpp)
  set_target_properties(libre3dmodeler PROPERTIES OUTPUT_NAME main)
else()
  add_executable(libre3dmodeler WIN32
    main/main.cpp
    ${win32_resources}
    ${x11_resources})
endif()

set(LIBRESPRITE_LIBS ${KEEP_INJECTIONS_BEGIN}
  app-lib
  base-lib
  cfg-lib
  clip
  css-lib
  doc-lib
  filters-lib
  fixmath-lib
  flic-lib
  gfx-lib
  render-lib
  she
  ui-lib
  undo
  delta
  ${KEEP_INJECTIONS_END}
  model3d-lib
  httplib
  ${LibArchive_LIBRARY}
  ${TINYXML2_LIBRARY}
  ${JPEG_LIBRARIES}
  ${GIF_LIBRARIES}
  ${PNG_LIBRARIES}
  ${WEBP_LIBRARIES}
  ${ZLIB_LIBRARIES}
  ${FREETYPE_LIBRARIES}
  ${PLATFORM_LIBS})
target_link_libraries(libre3dmodeler ${LIBRESPRITE_LIBS})

install(TARGETS libre3dmodeler
  RUNTIME DESTINATION bin)

install(DIRECTORY ../data
  DESTINATION share/libre3dmodeler)
else()
  add_custom_target(libre3dmodeler DEPENDS app-lib)
endif()

add_dependencies(libre3dmodeler copy_data)

######################################################################
# Tests

if(ENABLE_TESTS)
  include(FindTests)

  find_tests(model3d model3d-lib)
  # The other libraries depend on each other (base logs through she, doc
  # and render use app code...): their tests are linked like the program.
  if(GEN_ONLY)
    set(L3D_TEST_LIBS app-lib)
  else()
    set(L3D_TEST_LIBS ${LIBRESPRITE_LIBS})
  endif()
  find_tests(base ${L3D_TEST_LIBS})
  find_tests(gfx ${L3D_TEST_LIBS})
  find_tests(doc ${L3D_TEST_LIBS})
  find_tests(render ${L3D_TEST_LIBS})
  find_tests(css ${L3D_TEST_LIBS})
  find_tests(ui ${L3D_TEST_LIBS})
  find_tests(app/file ${L3D_TEST_LIBS})
  find_tests(app ${L3D_TEST_LIBS})
  find_tests(. ${L3D_TEST_LIBS})

  # The 3D model inside .ase files: linked like the program itself
  if(NOT GEN_ONLY)
    add_executable(model3d_ase_test app/file/model3d_ase_test.cpp)
    add_test(NAME model3d_ase_test COMMAND model3d_ase_test)
    target_link_libraries(model3d_ase_test gtest model3d-lib ${LIBRESPRITE_LIBS})
    set_target_properties(model3d_ase_test PROPERTIES COMPILE_FLAGS -DLINKED_WITH_SHE)
    if(NOT MSVC AND NOT APPLE)
      target_link_options(model3d_ase_test PRIVATE "-Wl,--strip-debug")
    endif()
  endif()
endif()
