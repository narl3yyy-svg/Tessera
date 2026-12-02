set(CMAKE_AUTOMOC ON)

add_executable(tessera
  src/main.cpp
  src/MainWindow.cpp
  src/MainWindow.h
  src/MainWindowSketch.cpp
  src/MainWindowTools.cpp
  src/MainWindowArrow.cpp
  src/SketchEditor.cpp
  src/SketchEditor.h
  src/SketchPalette.cpp
  src/ProfileCache.cpp
  src/SketchPalette.h
  src/ViewportSketch.cpp
  src/ViewportArrow.cpp
  src/ViewportTriad.cpp
  src/ViewportAnalysis.cpp
  src/CommandDialog.cpp
  src/CommandDialog.h
  src/MarkingMenu.cpp
  src/MarkingMenu.h
  src/ParameterCompleter.cpp
  src/ParameterCompleter.h
  src/ParametersDialog.cpp
  src/ParametersDialog.h
  src/Icons.cpp
  src/Theme.cpp
  src/Theme.h
  src/Icons.h
  src/Viewport.cpp
  src/GlxSurface.cpp
  src/TimelineBar.cpp
  src/MainWindowPrimitive.cpp
  src/MainWindowToolbox.cpp
  src/MainWindowVersions.cpp
  src/TimelineBar.h
  src/Viewport.h
  src/DrawingWindow.cpp
  src/DrawingWindow.h)
find_package(OpenGL REQUIRED COMPONENTS GLX)
find_package(X11 REQUIRED)
target_link_libraries(tessera PRIVATE tsr::api Qt6::Widgets Qt6::OpenGLWidgets OpenGL::GLX X11::X11 TKV3d TKOpenGl TKService TKMesh TKHLR TKTopAlgo TKG3d TKGeomBase)

include(GNUInstallDirs)
install(TARGETS tessera tessera-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES ${PROJECT_SOURCE_DIR}/packaging/org.tessera.Tessera.desktop
        DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/org.tessera.Tessera.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES ${PROJECT_SOURCE_DIR}/packaging/org.tessera.Tessera.xml
        DESTINATION ${CMAKE_INSTALL_DATADIR}/mime/packages)
