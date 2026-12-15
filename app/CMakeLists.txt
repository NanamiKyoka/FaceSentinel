find_package(OpenCV REQUIRED)
find_package(eclipse-paho-mqtt-c CONFIG QUIET)

qt_add_executable(facesentinel_app
    src/main.cpp
    src/core/AppController.cpp
    src/core/AppController.h
    src/core/DeviceIdentity.cpp
    src/core/DeviceIdentity.h
    src/core/SystemMonitor.cpp
    src/core/SystemMonitor.h
    src/engine/CameraPreviewItem.cpp
    src/engine/CameraPreviewItem.h
    src/engine/CameraWorker.cpp
    src/engine/CameraWorker.h
    src/hardware/DoorController.cpp
    src/hardware/DoorController.h
    src/server/WebServer.cpp
    src/server/WebServer.h
    src/storage/DatabaseManager.cpp
    src/storage/DatabaseManager.h
    src/sync/EdgeSyncManager.cpp
    src/sync/EdgeSyncManager.h
)

set_source_files_properties(qml/Theme.qml PROPERTIES
    QT_QML_SINGLETON_TYPE TRUE
)

qt_add_qml_module(facesentinel_app
    URI FaceSentinel.UI
    QML_FILES
        qml/Main.qml
        qml/Theme.qml
        qml/components/AppButton.qml
        qml/components/AppInput.qml
        qml/components/AppSlider.qml
        qml/components/HairlineDivider.qml
        qml/components/MetricStrip.qml
        qml/components/NavButton.qml
        qml/components/SideDrawer.qml
        qml/components/StatusBadge.qml
        qml/views/MonitorView.qml
        qml/views/DeviceView.qml
        qml/views/RecordsView.qml
        qml/views/GateView.qml
)

target_compile_definitions(facesentinel_app
    PRIVATE
        FACESENTINEL_APP_VERSION="${PROJECT_VERSION}"
)

target_include_directories(facesentinel_app
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${CMAKE_CURRENT_SOURCE_DIR}/src/core
        ${CMAKE_CURRENT_SOURCE_DIR}/src/engine
        ${CMAKE_CURRENT_SOURCE_DIR}/src/hardware
        ${CMAKE_CURRENT_SOURCE_DIR}/src/server
        ${CMAKE_CURRENT_SOURCE_DIR}/src/storage
        ${CMAKE_CURRENT_SOURCE_DIR}/src/sync
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(facesentinel_app
    PRIVATE
        facesentinel_engine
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

if(TARGET eclipse-paho-mqtt-c::paho-mqtt3a)
    target_link_libraries(facesentinel_app PRIVATE eclipse-paho-mqtt-c::paho-mqtt3a)
elseif(TARGET eclipse-paho-mqtt-c::paho-mqtt3a-static)
    target_link_libraries(facesentinel_app PRIVATE eclipse-paho-mqtt-c::paho-mqtt3a-static)
else()
    find_library(PAHO_MQTT3A_LIB NAMES paho-mqtt3a REQUIRED)
    target_link_libraries(facesentinel_app PRIVATE ${PAHO_MQTT3A_LIB})
endif()

if(WIN32)
    target_link_libraries(facesentinel_app PRIVATE ws2_32)
endif()
