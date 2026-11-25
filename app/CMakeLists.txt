find_package(OpenCV REQUIRED)

qt_add_executable(facesentinel_app
    src/main.cpp
    src/core/AppController.cpp
    src/core/AppController.h
    src/core/SystemMonitor.cpp
    src/core/SystemMonitor.h
    src/engine/CameraPreviewItem.cpp
    src/engine/CameraPreviewItem.h
    src/engine/CameraWorker.cpp
    src/engine/CameraWorker.h
    src/engine/FaceEngine.cpp
    src/engine/FaceEngine.h
    src/server/WebServer.cpp
    src/server/WebServer.h
    src/storage/DatabaseManager.cpp
    src/storage/DatabaseManager.h
)

set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(facesentinel_app
    URI FaceSentinel.UI
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/components/NavButton.qml
        qml/components/StatusBadge.qml
        qml/views/MonitorView.qml
        qml/views/EnrollView.qml
        qml/views/RecordsView.qml
)

target_include_directories(facesentinel_app
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
        ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
        ${CMAKE_CURRENT_SOURCE_DIR}/src/server
        ${CMAKE_CURRENT_SOURCE_DIR}/src/storage
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(facesentinel_app
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::QuickControls2
        Qt6::Sql
        Qt6::Network
        Qt6::WebSockets
        Qt6::Qml
        Qt6::QmlIntegration
        ${OpenCV_LIBS}
)

if(WIN32)
    target_link_libraries(facesentinel_app PRIVATE ws2_32)
endif()
