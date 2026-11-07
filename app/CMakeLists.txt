# app/CMakeLists.txt

add_executable(nbody
    nbody_main.cpp
)

target_link_libraries(nbody PRIVATE nbody_lib)
target_include_directories(nbody PRIVATE ${CMAKE_SOURCE_DIR}/src)

set_target_properties(nbody PROPERTIES 
    CXX_STANDARD 20 
    CXX_STANDARD_REQUIRED YES 
    CXX_EXTENSIONS NO
    OUTPUT_NAME "nbody"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_RELEASE "${CMAKE_CURRENT_BINARY_DIR}"
    RUNTIME_OUTPUT_DIRECTORY_DEBUG "${CMAKE_CURRENT_BINARY_DIR}"
)
