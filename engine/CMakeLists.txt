find_package(OpenCV REQUIRED)

add_library(facesentinel_engine STATIC
    include/engine/FaceEngine.h
    src/FaceEngine.cpp
)

target_include_directories(facesentinel_engine
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${OpenCV_INCLUDE_DIRS}
)

target_link_libraries(facesentinel_engine
    PUBLIC
        Qt6::Core
        ${OpenCV_LIBS}
)

add_executable(facesentinel_extractor
    src/extractor_main.cpp
)

target_include_directories(facesentinel_extractor
    PRIVATE
        ${CMAKE_SOURCE_DIR}/app/third_party
)

target_link_libraries(facesentinel_extractor
    PRIVATE
        facesentinel_engine
        Qt6::Core
)

if(WIN32)
    target_link_libraries(facesentinel_extractor PRIVATE ws2_32)
endif()
