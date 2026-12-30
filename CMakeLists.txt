# SPDX-FileCopyrightText: 2026 EvangeYu
# SPDX-License-Identifier: MIT
cmake_minimum_required(VERSION 3.22)
project(PinDesk VERSION 0.5.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_INSTALL_DEFAULT_DIRECTORY_PERMISSIONS
    OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)

if(MSVC)
  add_compile_options(/utf-8 /permissive- /W3)
else()
  add_compile_options(-Wall -Wextra)
endif()

include(GNUInstallDirs)
include(CTest)

# QNativeInterface::QWaylandApplication needs Qt 6.5; development and testing used Qt 6.8.
find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network)

# Qt 6.8 links AGL. The SDK of macOS 26 does not have it any more, and nothing here uses it.
if(APPLE AND TARGET WrapOpenGL::WrapOpenGL)
  get_target_property(opengl_libraries WrapOpenGL::WrapOpenGL INTERFACE_LINK_LIBRARIES)
  list(FILTER opengl_libraries EXCLUDE REGEX "AGL(\\.framework.*)?$")
  set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "${opengl_libraries}")
endif()

# --- core: images, geometry, the pin set, session files. Qt Core and Gui only. ---------
add_library(pd_core STATIC
  src/core/box.cpp
  src/core/geometry.cpp
  src/core/i18n.cpp
  src/core/orientation.cpp
  src/core/screen_layout.cpp
  src/core/placement.cpp
  src/core/pin_manager.cpp
  src/core/shortcut_spec.cpp
  src/storage/image_files.cpp
  src/storage/session_store.cpp
  translations/translations.qrc
)
target_include_directories(pd_core PUBLIC src)
target_link_libraries(pd_core PUBLIC Qt6::Gui)

# --- ui: the same selection overlay and pin view on every platform. --------------------
add_library(pd_ui STATIC
  src/ui/frame_edit.cpp
  src/ui/selection_overlay.cpp
  src/ui/selection_session.cpp
  src/ui/ghost_drag.cpp
  src/ui/pin_boxes.cpp
  src/ui/pin_crop.cpp
  src/ui/pin_window.cpp
  src/ui/manage_panel.cpp
  src/platform/window_backend.cpp
)
target_link_libraries(pd_ui PUBLIC pd_core Qt6::Widgets)
if(WIN32)
  target_link_libraries(pd_ui PUBLIC dwmapi user32)
endif()

# --- the program ------------------------------------------------------------------------
add_executable(pindesk WIN32
  src/app/main.cpp
  src/app/cli.cpp
  src/app/ipc.cpp
  src/app/controller.cpp
  src/platform/platform.cpp
  src/platform/capture_backend.h
  src/platform/qt/qt_screen_capture.cpp
  resources/resources.qrc
)
target_link_libraries(pindesk PRIVATE pd_ui Qt6::Network)
target_compile_definitions(pindesk PRIVATE PINDESK_VERSION="${PROJECT_VERSION}")
if(NOT APPLE)
  install(TARGETS pindesk RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()

if(WIN32)
  target_sources(pindesk PRIVATE
    src/platform/windows/win_hotkeys.cpp
    src/platform/windows/win_integration.cpp
  )
  target_link_libraries(pindesk PRIVATE advapi32 shell32)
  qt_generate_deploy_app_script(TARGET pindesk OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
  install(CODE "get_filename_component(CMAKE_INSTALL_PREFIX \"\${CMAKE_INSTALL_PREFIX}\" ABSOLUTE)")
  install(SCRIPT ${deploy_script})
  if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION ${CMAKE_INSTALL_BINDIR})
    include(InstallRequiredSystemLibraries)
  endif()
  # The installer carries Qt's DLLs, so Qt's licence texts go with them.
  install(FILES LICENSE THIRD-PARTY-NOTICES.md THIRD-PARTY-NOTICES.zh-CN.md
                packaging/windows/licenses/LGPL-3.0.txt packaging/windows/licenses/GPL-3.0.txt
          DESTINATION licenses)
  set(CPACK_GENERATOR NSIS)
  set(CPACK_NSIS_DISPLAY_NAME "PinDesk")
  set(CPACK_PACKAGE_EXECUTABLES pindesk "PinDesk")
  set(CPACK_NSIS_MODIFY_PATH OFF)
elseif(APPLE)
  if(CMAKE_OSX_DEPLOYMENT_TARGET AND CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS 14.0)
    message(FATAL_ERROR "PinDesk needs macOS 14: set CMAKE_OSX_DEPLOYMENT_TARGET to 14.0, or use the preset macos-release.")
  endif()
  enable_language(OBJCXX)
  set(CMAKE_OBJCXX_STANDARD 20)
  set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
  target_sources(pindesk PRIVATE
    src/platform/mac/mac_capture.h
    src/platform/mac/mac_capture.mm
    src/platform/mac/mac_hotkeys.h
    src/platform/mac/mac_hotkeys.cpp
    src/platform/mac/mac_integration.cpp
    src/platform/mac/mac_launch.cpp
    src/platform/mac/mac_windows.mm
    resources/pindesk.icns
  )
  set_source_files_properties(src/platform/mac/mac_capture.mm src/platform/mac/mac_windows.mm
                              PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
  set_source_files_properties(resources/pindesk.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  target_link_libraries(pindesk PRIVATE
    "-framework AppKit" "-framework Carbon" "-framework CoreGraphics" "-framework QuartzCore" "-framework ScreenCaptureKit")
  configure_file(packaging/macos/Info.plist.in ${CMAKE_CURRENT_BINARY_DIR}/Info.plist.in @ONLY)
  set_target_properties(pindesk PROPERTIES
    OUTPUT_NAME PinDesk
    INSTALL_RPATH "@executable_path/../Frameworks"  # macdeployqt puts Qt there, but does not add the path
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_BINARY_DIR}/Info.plist.in)

  # The permission to record the screen belongs to the signature. "-" is a signature without an identity:
  # it changes with every build, and macOS asks again. A certificate of your own keeps the permission.
  set(PINDESK_CODESIGN_IDENTITY "-" CACHE STRING "Name of the certificate in the keychain that signs PinDesk.app")
  if(NOT PINDESK_CODESIGN_IDENTITY STREQUAL "-")
    add_custom_command(TARGET pindesk POST_BUILD
      COMMAND codesign --force --sign ${PINDESK_CODESIGN_IDENTITY} $<TARGET_BUNDLE_DIR:pindesk> VERBATIM)
  endif()

  install(CODE "get_filename_component(CMAKE_INSTALL_PREFIX \"\${CMAKE_INSTALL_PREFIX}\" ABSOLUTE)")
  # In this order: the app, the licence texts, Qt's frameworks (macdeployqt), and the signature over all of it.
  install(TARGETS pindesk BUNDLE DESTINATION .)
  install(FILES LICENSE THIRD-PARTY-NOTICES.md THIRD-PARTY-NOTICES.zh-CN.md
                packaging/windows/licenses/LGPL-3.0.txt packaging/windows/licenses/GPL-3.0.txt
          DESTINATION PinDesk.app/Contents/Resources/licenses)
  qt_generate_deploy_app_script(TARGET pindesk OUTPUT_SCRIPT deploy_script NO_UNSUPPORTED_PLATFORM_ERROR)
  install(SCRIPT ${deploy_script})
  install(CODE "
    execute_process(COMMAND codesign --force --deep --sign \"${PINDESK_CODESIGN_IDENTITY}\"
                            \"\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/PinDesk.app\"
                    RESULT_VARIABLE signed)
    if(NOT signed EQUAL 0)
      message(FATAL_ERROR \"codesign failed\")
    endif()")
  set(CPACK_GENERATOR DragNDrop)
  set(CPACK_DMG_VOLUME_NAME "PinDesk")
  set(CPACK_DMG_SLA_USE_RESOURCE_FILE_LICENSE OFF)
elseif(UNIX)
  find_package(Qt6 6.5 REQUIRED COMPONENTS DBus)
  target_sources(pindesk PRIVATE
    src/platform/linux/kwin_capture.cpp
    src/platform/linux/portal_bus.cpp
    src/platform/linux/portal_capture.cpp
    src/platform/linux/portal_shortcuts.cpp
    src/platform/linux/layer_shell_backend.cpp
    src/platform/linux/desktop_entry.cpp
  )
  target_link_libraries(pindesk PRIVATE Qt6::DBus)

  # One function of libwayland-client (wl_display_roundtrip) is used to know that the
  # compositor has processed what was sent. Only the runtime library is needed.
  find_library(PINDESK_WAYLAND_CLIENT NAMES wayland-client libwayland-client.so.0)
  if(PINDESK_WAYLAND_CLIENT)
    target_compile_definitions(pindesk PRIVATE PINDESK_HAVE_WAYLAND_CLIENT)
    target_link_libraries(pindesk PRIVATE ${PINDESK_WAYLAND_CLIENT})
  else()
    message(WARNING "libwayland-client not found: captures on Wayland cannot wait for the compositor.")
  endif()

  # `pindesk install` makes the desktop start the program from wherever it is, also from the
  # build folder. A search path left in there would decide where its libraries come from, and
  # with unpacked development packages it can point into a folder anybody may fill (/tmp).
  option(PINDESK_BUILD_RPATH "Keep the build machine's library paths in the program (only for a Qt outside the system folders)" OFF)
  if(NOT PINDESK_BUILD_RPATH)
    set_target_properties(pindesk PROPERTIES SKIP_BUILD_RPATH ON)
  endif()

  # Optional module: per-pin layer surfaces on KDE Plasma. The program itself does not
  # link LayerShellQt and falls back to ordinary windows when the module cannot be loaded.
  option(PINDESK_LAYER_SHELL "Build the LayerShellQt module (pins stay on top on KDE Wayland)" ON)
  set(PINDESK_MODULE_DIR ${CMAKE_INSTALL_FULL_LIBDIR}/pindesk)
  target_compile_definitions(pindesk PRIVATE
    PINDESK_MODULE_NAME="libpindesk_layershell.so"
    PINDESK_MODULE_INSTALL_DIR="${PINDESK_MODULE_DIR}")
  if(PINDESK_LAYER_SHELL)
    find_package(LayerShellQt QUIET)
    if(TARGET LayerShellQt::Interface)
      add_library(pindesk_layershell MODULE src/platform/linux/layer_shell_module.cpp)
      target_include_directories(pindesk_layershell PRIVATE src)
      target_link_libraries(pindesk_layershell PRIVATE Qt6::Gui LayerShellQt::Interface)
      set_target_properties(pindesk_layershell PROPERTIES AUTOMOC OFF)
      if(NOT PINDESK_BUILD_RPATH)
        set_target_properties(pindesk_layershell PROPERTIES SKIP_BUILD_RPATH ON)
      endif()
      add_dependencies(pindesk pindesk_layershell)
      install(TARGETS pindesk_layershell LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}/pindesk)
    else()
      message(WARNING "LayerShellQt not found: building with ordinary windows only.")
    endif()
  endif()

  configure_file(packaging/linux/io.github.pindesk.desktop.in
                 ${CMAKE_CURRENT_BINARY_DIR}/io.github.pindesk.desktop @ONLY)
  install(FILES ${CMAKE_CURRENT_BINARY_DIR}/io.github.pindesk.desktop
          DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
  install(FILES resources/pindesk.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
  install(FILES packaging/linux/PinDesk.kwinrule DESTINATION ${CMAKE_INSTALL_DATADIR}/pindesk)
  install(FILES packaging/linux/copyright THIRD-PARTY-NOTICES.md THIRD-PARTY-NOTICES.zh-CN.md
          DESTINATION ${CMAKE_INSTALL_DATADIR}/doc/pindesk)

  set(CPACK_GENERATOR DEB)
  set(CPACK_DEBIAN_PACKAGE_MAINTAINER "EvangeYu")
  set(CPACK_DEBIAN_PACKAGE_SECTION graphics)
  if(TARGET pindesk_layershell)
    set(PINDESK_MODULE_FILE "$<TARGET_FILE:pindesk_layershell>")
  endif()
  configure_file(packaging/linux/deb-dependencies.cmake.in ${CMAKE_CURRENT_BINARY_DIR}/deb-dependencies.cmake.in @ONLY)
  file(GENERATE OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/deb-dependencies.cmake
       INPUT ${CMAKE_CURRENT_BINARY_DIR}/deb-dependencies.cmake.in)
  set(CPACK_PROJECT_CONFIG_FILE ${CMAKE_CURRENT_BINARY_DIR}/deb-dependencies.cmake)
  set(CPACK_DEBIAN_FILE_NAME DEB-DEFAULT)
  set(CPACK_PACKAGING_INSTALL_PREFIX "/usr")
endif()

set(CPACK_PACKAGE_NAME "pindesk")
set(CPACK_PACKAGE_VENDOR "PinDesk")
set(CPACK_RESOURCE_FILE_LICENSE ${CMAKE_CURRENT_SOURCE_DIR}/LICENSE)
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "PinDesk - capture a region and keep it on the desktop")
include(CPack)

# --- tests ------------------------------------------------------------------------------
if(BUILD_TESTING)
  find_package(Qt6 6.5 REQUIRED COMPONENTS Test)
  function(pd_test name)
    add_executable(${name} tests/${name}.cpp)
    target_link_libraries(${name} PRIVATE ${ARGN} Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
  endfunction()
  pd_test(test_geometry pd_core)
  pd_test(test_screen_layout pd_core)
  pd_test(test_orientation pd_core)
  pd_test(test_pins pd_core)
  pd_test(test_session pd_core)
  pd_test(test_images pd_core)
  pd_test(test_shortcuts pd_core)
  pd_test(test_translations pd_core)
  target_compile_definitions(test_translations PRIVATE PINDESK_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
  pd_test(test_mac_launch pd_core)
  target_sources(test_mac_launch PRIVATE src/platform/mac/mac_launch.cpp)
  pd_test(test_selection pd_ui)
  pd_test(test_pin_window pd_ui)

  if(UNIX AND NOT APPLE)
    # The real program, started without a display and with a home folder of its own.
    pd_test(test_program Qt6::Gui)
    target_compile_definitions(test_program PRIVATE PINDESK_PROGRAM="$<TARGET_FILE:pindesk>")
    add_dependencies(test_program pindesk)
  endif()

  if(UNIX AND NOT APPLE AND TARGET LayerShellQt::Interface)
    # Helper for tests/desktop/run_nested.py: paints a known pattern on every screen.
    add_executable(pindesk_test_pattern tests/desktop/pattern.cpp)
    target_link_libraries(pindesk_test_pattern PRIVATE Qt6::Widgets LayerShellQt::Interface)
    # A stand-in for the module above that refuses to make layer surfaces.
    add_library(pindesk_test_refusing MODULE tests/desktop/refusing_module.cpp)
    target_include_directories(pindesk_test_refusing PRIVATE src)
    target_link_libraries(pindesk_test_refusing PRIVATE Qt6::Core)
  endif()
endif()
