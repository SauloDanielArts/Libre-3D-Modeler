# Libre 3D Modeler
# Copyright (C) 2026  Libre 3D Modeler contributors
#
# The 3D model library: mesh, primitives, text format (no UI, no dependencies).

add_library(model3d-lib
  mesh.cpp
  primitives.cpp
  serialize.cpp
  anim.cpp
  uv.cpp
  ops.cpp
  tools.cpp
  obj_export.cpp
  import.cpp
  export.cpp
  render.cpp
  canvas.cpp
  orientation.cpp
  editor.cpp
  editor_ui.cpp
  editor_paint.cpp
  editor_uv.cpp
  editor_side.cpp
  editor_density.cpp
  editor_uvgroups.cpp
  texture_ops.cpp
  editor_material.cpp
  editor_objects.cpp
  editor_anim.cpp
  editor_camera.cpp
  editor_light.cpp
  editor_audio.cpp
  editor_fx.cpp
  camera_fx.cpp
  modifiers.cpp
  csg.cpp
  editor_mod.cpp
  editor_tools.cpp
  camera.cpp
  light.cpp
  audio.cpp
  audio_decode.cpp
  video.cpp
  outliner.cpp)

target_link_libraries(model3d-lib ${TINYXML2_LIBRARY} ${ZLIB_LIBRARIES})
if(WIN32)
  # Media Foundation (part of Windows): the H.264 MP4 writer in video.cpp
  target_link_libraries(model3d-lib mfplat mfreadwrite mfuuid ole32)
endif()
if(ANDROID)
  # MediaCodec and MediaMuxer (part of Android): the H.264 MP4 writer in video.cpp.
  # Calls newer than the lowest Android version are checked at run time.
  target_link_libraries(model3d-lib mediandk)
  target_compile_definitions(model3d-lib PRIVATE __ANDROID_UNAVAILABLE_SYMBOLS_ARE_WEAK__)
endif()
