cmake_minimum_required(VERSION 3.21)
project(RSCToolbar VERSION 0.4.6 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
qt_add_executable(RSCToolbar MACOSX_BUNDLE main.cpp SharedWatch.h)
target_link_libraries(RSCToolbar PRIVATE Qt6::Widgets Qt6::Network)
set_target_properties(RSCToolbar PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "RSC Antenna Toolbar" MACOSX_BUNDLE_GUI_IDENTIFIER "it.rsc.toolbar" MACOSX_BUNDLE_SHORT_VERSION_STRING "0.4.6")

if(APPLE)
 target_link_libraries(RSCToolbar PRIVATE "-framework ApplicationServices")
endif()


add_executable(RSCSharedChecks EXCLUDE_FROM_ALL tests/shared.cpp)

add_executable(RSCPanelCheck EXCLUDE_FROM_ALL main.cpp SharedWatch.h)
target_compile_definitions(RSCPanelCheck PRIVATE RSC_OFFLINE_PANE_TEST=1)
target_link_libraries(RSCPanelCheck PRIVATE Qt6::Widgets Qt6::Network)
if(APPLE)
 target_link_libraries(RSCPanelCheck PRIVATE "-framework ApplicationServices")
endif()
