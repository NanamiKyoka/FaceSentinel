add_executable(test_face_engine
    test_face_engine.cpp
)

target_include_directories(test_face_engine
    PRIVATE
        ${CMAKE_SOURCE_DIR}/app/src
)

target_link_libraries(test_face_engine
    PRIVATE
        facesentinel_engine
        Qt6::Test
)

target_compile_definitions(test_face_engine
    PRIVATE
        FACESENTINEL_SOURCE_MODELS_DIR="${CMAKE_SOURCE_DIR}/models"
)

add_test(NAME test_face_engine COMMAND test_face_engine)

if(BUILD_EDGE_APP)
    add_executable(test_edge_storage
        test_edge_storage.cpp
        ${CMAKE_SOURCE_DIR}/app/src/storage/DatabaseManager.cpp
        ${CMAKE_SOURCE_DIR}/app/src/storage/DatabaseManager.h
        ${CMAKE_SOURCE_DIR}/app/src/core/DeviceIdentity.cpp
        ${CMAKE_SOURCE_DIR}/app/src/core/DeviceIdentity.h
        ${CMAKE_SOURCE_DIR}/app/src/hardware/DoorController.cpp
        ${CMAKE_SOURCE_DIR}/app/src/hardware/DoorController.h
        ${CMAKE_SOURCE_DIR}/app/src/core/ScheduleUtil.h
    )

    target_include_directories(test_edge_storage
        PRIVATE
            ${CMAKE_SOURCE_DIR}/app/src
    )

    target_link_libraries(test_edge_storage
        PRIVATE
            Qt6::Core
            Qt6::Sql
            Qt6::Test
    )

    add_test(NAME test_edge_storage COMMAND test_edge_storage)
endif()
