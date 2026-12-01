# TempMonitor - build multipiattaforma (Windows / Linux / macOS)
#
#   cmake -B build -DFLTK_DIR=<percorso con FLTKConfig.cmake>
#   cmake --build build --config Release
#
cmake_minimum_required(VERSION 3.16)
project(TempMonitor VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

option(TEMPMON_BUILD_GUI   "Compila l'interfaccia FLTK" ON)
option(TEMPMON_BUILD_TESTS "Compila il test del core (senza GUI)" ON)

if(MSVC)
  add_compile_options(/utf-8 /W3)
  add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
endif()
if(WIN32)
  add_compile_definitions(NOMINMAX)
endif()

find_package(Threads REQUIRED)

add_library(tempmon_core STATIC
  src/core/CsvWriter.cpp
  src/core/History.cpp
  src/core/Monitor.cpp
  src/core/Scheduler.cpp
  src/core/TimeUtil.cpp
  src/core/Trigger.cpp
  src/platform/ProviderFactory.cpp
  src/platform/WindowsSensors.cpp
  src/platform/LinuxSensors.cpp
  src/platform/MacSensors.cpp
  src/platform/NvmlSensors.cpp
  src/platform/SimulatedSensors.cpp
)
target_include_directories(tempmon_core PUBLIC src)
target_link_libraries(tempmon_core PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(WIN32)
  target_link_libraries(tempmon_core PUBLIC wbemuuid ole32 oleaut32)
elseif(APPLE)
  target_link_libraries(tempmon_core PUBLIC "-framework IOKit" "-framework CoreFoundation")
endif()

if(TEMPMON_BUILD_TESTS)
  add_executable(TempMonitorSelfTest tests/core_selftest.cpp)
  target_link_libraries(TempMonitorSelfTest PRIVATE tempmon_core)
endif()

if(TEMPMON_BUILD_GUI)
  # FLTK 1.4 esporta il target fltk::fltk; FLTK 1.3 il target "fltk"
  find_package(FLTK CONFIG QUIET)
  if(TARGET fltk::fltk)
    set(TEMPMON_FLTK fltk::fltk)
  elseif(TARGET fltk)
    set(TEMPMON_FLTK fltk)
  else()
    find_package(FLTK REQUIRED)  # modulo FindFLTK (pacchetti di sistema, es. libfltk1.3-dev)
    include_directories(${FLTK_INCLUDE_DIR})
    set(TEMPMON_FLTK ${FLTK_LIBRARIES})
  endif()

  add_executable(TempMonitor WIN32 MACOSX_BUNDLE
    src/main.cpp
    src/gui/MainWindow.cpp
    src/gui/SensorTable.cpp
    src/gui/ChartWidget.cpp
  )
  target_link_libraries(TempMonitor PRIVATE tempmon_core ${TEMPMON_FLTK})
  if(APPLE)
    set_target_properties(TempMonitor PROPERTIES MACOSX_BUNDLE_BUNDLE_NAME "TempMonitor")
  endif()
endif()
