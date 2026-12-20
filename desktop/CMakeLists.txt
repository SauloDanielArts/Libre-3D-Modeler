# Libre3DModeler Desktop Integration Module
# Copyright (C) 2016  Gabriel Rauter
# Copyright (C) 2016  David Capello
# Copyright (C) 2016  Matthias Mailänder
# Copyright (C) 2023  Alexander Wilms
#
# Licensed under the the MIT License (https://opensource.org/licenses/MIT).

if(UNIX AND NOT APPLE)
  # Desktop shortcut
  install(FILES libre3dmodeler.desktop
          DESTINATION share/applications)

  # Icons
  install(DIRECTORY icons
          DESTINATION share)

  # Package gallery integration
  install(FILES io.github.saulodanielarts.libre3dmodeler.metainfo.xml
          DESTINATION share/metainfo)

  # GNOME Thumbnailer
  install(FILES mime/aseprite.xml mime/libre3dmodeler.xml
          DESTINATION share/mime/packages)
  install(PROGRAMS libre3dmodeler-thumbnailer
          DESTINATION bin)
  install(FILES gnome/libre3dmodeler.thumbnailer
          DESTINATION share/thumbnailers)

  # Qt Thumbnailer
  if(WITH_QT_THUMBNAILER)
    add_subdirectory(kde)
  endif()
endif()
