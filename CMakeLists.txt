cmake_minimum_required(VERSION 3.21)
project(ISELTS VERSION 0.8.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Concurrent)

qt_add_executable(iselts WIN32
    src/main.cpp
    src/MainWindow.cpp
    src/MainWindow.h
    src/ProjectManager.cpp
    src/ProjectManager.h
    src/CodeEditor.cpp
    src/CodeEditor.h
    src/Highlighter.cpp
    src/Highlighter.h
    src/ToolchainSettings.cpp
    src/ToolchainSettings.h
    src/BundledTools.cpp
    src/BundledTools.h
    src/BuildPipeline.cpp
    src/BuildPipeline.h
    src/FlashManager.cpp
    src/FlashManager.h
    src/ProcessRunner.cpp
    src/ProcessRunner.h
    src/ReportData.cpp
    src/ReportData.h
    src/ReportWidget.cpp
    src/ReportWidget.h
    src/ErrorExplainer.cpp
    src/ErrorExplainer.h
    src/McsGenerator.h
    src/VcdParser.cpp
    src/VcdParser.h
    src/WaveformWidget.cpp
    src/WaveformWidget.h
    src/SimManager.cpp
    src/SimManager.h
    src/VerilogPorts.cpp
    src/VerilogPorts.h
    src/BoardPins.cpp
    src/BoardPins.h
    src/PinConstraintWidget.cpp
    src/PinConstraintWidget.h
    src/BoardLock.cpp
    src/BoardLock.h
    src/BuildCache.cpp
    src/BuildCache.h
    src/SelfTest.cpp
    resources/icons.qrc
    resources/appicon.rc
)

target_link_libraries(iselts PRIVATE Qt6::Widgets Qt6::Concurrent)

install(TARGETS iselts BUNDLE DESTINATION . RUNTIME DESTINATION bin)