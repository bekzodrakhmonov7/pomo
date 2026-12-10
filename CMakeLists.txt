cmake_minimum_required(VERSION 3.21)
project(pomo VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2 Concurrent Test)

# Everything but main.cpp, shared by the app and the tests, so each source
# compiles once and a new file in src/ needs no line here.
file(GLOB pomo_sources CONFIGURE_DEPENDS src/*.cpp src/*.h)
list(REMOVE_ITEM pomo_sources ${CMAKE_SOURCE_DIR}/src/main.cpp)
add_library(pomo_core STATIC ${pomo_sources})
target_include_directories(pomo_core PUBLIC src)
target_link_libraries(pomo_core PUBLIC
  Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)
target_compile_options(pomo_core PUBLIC -Wall -Wextra)
# The one place the version is written; the app, the state it publishes and
# the bar widget's manifest all take it from here.
target_compile_definitions(pomo_core PUBLIC POMO_VERSION="${PROJECT_VERSION}")

add_executable(pomo src/main.cpp src/resources.qrc)
target_link_libraries(pomo PRIVATE pomo_core)

# What every test program shares: the rigs of tests/rig.h, and the resources,
# since the tests load the real Main.qml. Objects, so each is compiled once.
enable_testing()
add_library(pomo_test_rig OBJECT tests/rig.cpp tests/rig.h src/resources.qrc)
target_link_libraries(pomo_test_rig PUBLIC pomo_core Qt6::Concurrent Qt6::Test)
# Each tests/*_tests.cpp is a test program of its own, named after its file
# and known to ctest by that name, so a new one needs no line here.
file(GLOB pomo_test_sources CONFIGURE_DEPENDS tests/*_tests.cpp)
foreach(source ${pomo_test_sources})
  get_filename_component(name ${source} NAME_WE)
  add_executable(${name} ${source})
  target_link_libraries(${name} PRIVATE pomo_test_rig)
  add_test(NAME ${name} COMMAND ${name})
  set_tests_properties(${name} PROPERTIES ENVIRONMENT QT_QPA_PLATFORM=offscreen)
endforeach()
# The stats view's tests run seven hours behind UTC, in a zone with no
# daylight saving, so a day that slips by one fails them on any computer:
# east of UTC such a slip doesn't show.
set_property(TEST stats_view_tests APPEND PROPERTY ENVIRONMENT TZ=America/Phoenix)
# The built program itself, from its commands to quitting, in a throwaway home.
add_test(NAME smoke COMMAND ${CMAKE_SOURCE_DIR}/tests/smoke.sh $<TARGET_FILE:pomo>)

# `cmake --install build --prefix ~/.local` puts the app in the launcher
# before it is packaged; a package installs the same files under /usr.
include(GNUInstallDirs)
install(TARGETS pomo RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES share/pomo.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
install(FILES share/pomo.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
install(FILES LICENSE DESTINATION ${CMAKE_INSTALL_DATADIR}/licenses/pomo)
