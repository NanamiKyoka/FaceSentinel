cmake_minimum_required(VERSION 3.21)

project(FaceSentinel
    VERSION 0.3.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(BUILD_EDGE_APP "Build Qt Quick edge terminal app" ON)
option(BUILD_TESTS "Build C++ and Qt unit tests" ON)

if(BUILD_EDGE_APP)
    find_package(Qt6 6.5 REQUIRED COMPONENTS
        Core
        Gui
        Quick
        QuickControls2
        Sql
        Network
        WebSockets
        Qml
        QmlIntegration
    )
    qt_standard_project_setup(REQUIRES 6.5)
else()
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core)
    qt_standard_project_setup(REQUIRES 6.5)
endif()

add_subdirectory(engine)
if(BUILD_EDGE_APP)
    add_subdirectory(app)
endif()

if(BUILD_TESTS AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt")
    find_package(Qt6 6.5 QUIET COMPONENTS Test)
    if(Qt6Test_FOUND)
        enable_testing()
        add_subdirectory(tests)
    endif()
endif()
