cmake_minimum_required(VERSION 3.21)

project(FaceSentinel
    VERSION 0.1.0
    LANGUAGES CXX
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

find_package(Qt6 6.8 REQUIRED COMPONENTS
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

qt_standard_project_setup(REQUIRES 6.8)

add_subdirectory(engine)
add_subdirectory(app)
