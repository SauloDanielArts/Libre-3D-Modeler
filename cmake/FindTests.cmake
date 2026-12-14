# Copyright (C) 2001-2016  David Capello
# Copyright (C) 2026  Libre 3D Modeler contributors
# Find tests and add rules to compile them and run them

function(find_tests dir dependencies)
  file(GLOB tests ${CMAKE_CURRENT_SOURCE_DIR}/${dir}/*_tests.cpp)
  list(REMOVE_AT ARGV 0)

  # Add gtest include directory so we can #include <gtest/gtest.h> in tests source code
  include_directories(${CMAKE_SOURCE_DIR}/third_party/gtest/include)

  # See if the test is linked with "she" library.
  list(FIND ARGV she link_with_she)
  if(NOT link_with_she EQUAL -1)
    set(extra_definitions -DLINKED_WITH_SHE)
  endif()

  foreach(testsourcefile ${tests})
    get_filename_component(testname ${testsourcefile} NAME_WE)

    add_executable(${testname} ${testsourcefile})
    add_test(NAME ${testname} COMMAND ${testname})

    if(MSVC)
      # Fix problem compiling gen from a Visual Studio solution
      set_target_properties(${testname}
        PROPERTIES LINK_FLAGS -ENTRY:"mainCRTStartup")
    endif()

    target_link_libraries(${testname} gtest ${ARGV} ${PLATFORM_LIBS})
    # the "she" library (pulled by doc-lib) needs libXi after it on Linux
    if(UNIX AND NOT APPLE)
      find_library(L3D_XI_LIBRARY Xi)
      if(L3D_XI_LIBRARY)
        target_link_libraries(${testname} "-Wl,--no-as-needed" "-lXi")
      endif()
    endif()

    if(extra_definitions)
      set_target_properties(${testname}
        PROPERTIES COMPILE_FLAGS ${extra_definitions})
    endif()

    # A test linked with the whole program is as big as the program
    # (about 250 MB with debug info): its debug info is left out.
    if(extra_definitions AND NOT MSVC AND NOT APPLE)
      target_link_options(${testname} PRIVATE "-Wl,--strip-debug")
    endif()
  endforeach()
endfunction()
