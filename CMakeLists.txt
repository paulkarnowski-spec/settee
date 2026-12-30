cmake_minimum_required(VERSION 3.21)
project(Settee VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()

find_package(Qt6 6.4 REQUIRED COMPONENTS Core Gui Network OpenGL Qml Quick ShaderTools)
qt_standard_project_setup()
if(POLICY CMP0071)
  cmake_policy(SET CMP0071 NEW)
endif()

find_package(PkgConfig REQUIRED)
if(WIN32)
  # MSYS2's mpv.pc gives a path only MSYS2 programs understand.
  find_path(MPV_INCLUDE_DIR mpv/render_d3d11.h REQUIRED) # new in mpv 0.42
  find_library(MPV_LIBRARY NAMES mpv libmpv REQUIRED)
  add_library(PkgConfig::MPV UNKNOWN IMPORTED)
  set_target_properties(PkgConfig::MPV PROPERTIES
    IMPORTED_LOCATION "${MPV_LIBRARY}" INTERFACE_INCLUDE_DIRECTORIES "${MPV_INCLUDE_DIR}")
else()
  pkg_check_modules(MPV REQUIRED IMPORTED_TARGET mpv)
endif()
pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)

# Everything without a window lives in a library so that the tests can link it.
qt_add_library(settee_core STATIC
  src/didl.cpp src/didl.h
  src/dlna.cpp src/dlna.h
  src/hdr.cpp src/hdr.h src/hdrinfo.h
  src/history.cpp src/history.h
  src/media.cpp src/media.h
  src/rtx.cpp src/rtx.h
  src/steam.cpp src/steam.h
  src/vdf.cpp src/vdf.h
)
target_include_directories(settee_core PUBLIC src)
target_link_libraries(settee_core PUBLIC Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml)

qt_add_executable(settee
  src/main.cpp
  src/app.cpp src/app.h
  src/browser.cpp src/browser.h
  src/gamepad.cpp src/gamepad.h
  src/player.cpp src/player.h
  src/thumbnails.cpp src/thumbnails.h
)
if(WIN32)
  # HDR needs Direct3D: QQuickRhiItem's RGB10A2 (Qt 6.8) and mpv's D3D11 render API (0.42).
  if(Qt6_VERSION VERSION_LESS 6.8)
    message(FATAL_ERROR "Windows builds need Qt 6.8 or later")
  endif()
  find_package(Qt6 QUIET OPTIONAL_COMPONENTS GuiPrivate) # a package of its own since 6.10
  target_sources(settee PRIVATE packaging/settee.rc src/mpvitem_d3d11.cpp src/mpvitem_d3d11.h)
  target_sources(settee_core PRIVATE src/hdr_win.cpp)
  target_link_libraries(settee_core PUBLIC user32 dxgi dxguid)
  set_target_properties(settee PROPERTIES WIN32_EXECUTABLE TRUE)
  target_sources(settee PRIVATE src/hdrinfo_win.cpp)
  target_link_libraries(settee PRIVATE netapi32 mpr advapi32 powrprof Qt6::GuiPrivate)
else()
  target_sources(settee PRIVATE src/mpvitem_gl.cpp src/mpvitem_gl.h)
endif()

# Put the QML files next to the module's qmldir instead of in a qml/ subfolder.
file(GLOB qml_files RELATIVE ${CMAKE_CURRENT_SOURCE_DIR} CONFIGURE_DEPENDS qml/*.qml)
foreach(f ${qml_files})
  get_filename_component(name ${f} NAME)
  set_source_files_properties(${f} PROPERTIES QT_RESOURCE_ALIAS ${name})
endforeach()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(settee
  URI Settee
  VERSION 1.0
  RESOURCE_PREFIX /qt/qml
  NO_PLUGIN
  QML_FILES ${qml_files}
  RESOURCES
    assets/fonts/Figtree_400Regular.ttf assets/fonts/Figtree_500Medium.ttf
    assets/fonts/Figtree_600SemiBold.ttf assets/fonts/Figtree_700Bold.ttf
    assets/fonts/lucide.ttf
    assets/icon.png
    assets/steam/portrait.png assets/steam/landscape.png
    assets/steam/hero.png assets/steam/logo.png
)
qt_add_shaders(settee "settee_shaders" PREFIX "/shaders" BASE qml FILES qml/rounded.frag qml/hdr.frag)
target_link_libraries(settee PRIVATE settee_core
  Qt6::OpenGL Qt6::Quick PkgConfig::MPV PkgConfig::SDL2)
target_compile_definitions(settee PRIVATE SETTEE_VERSION="${PROJECT_VERSION}")

include(GNUInstallDirs)
install(TARGETS settee RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
if(UNIX AND NOT APPLE)
  install(FILES packaging/settee.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES assets/icon.png DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME settee.png)
endif()

option(SETTEE_TESTS "Build the unit tests" ON)
if(SETTEE_TESTS)
  enable_testing()
  find_package(Qt6 REQUIRED COMPONENTS Test)
  foreach(t tst_vdf tst_dlna tst_history tst_hdr tst_rtx)
    qt_add_executable(${t} tests/${t}.cpp)
    set_target_properties(${t} PROPERTIES WIN32_EXECUTABLE FALSE)
    target_link_libraries(${t} PRIVATE settee_core Qt6::Test)
    add_test(NAME ${t} COMMAND ${t})
    set_tests_properties(${t} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endforeach()
endif()
