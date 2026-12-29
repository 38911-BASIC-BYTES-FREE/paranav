# ParaNav Phone native part: the firmware program (src/main.cpp) + navcore + the phone platform layer
cmake_minimum_required(VERSION 3.22.1)
project(paranavphone CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(REPO ${CMAKE_CURRENT_SOURCE_DIR}/../../../../..)
set(NAVCORE ${REPO}/lib/navcore/src)
file(GLOB NAVCORE_SRC ${NAVCORE}/*.cpp ${NAVCORE}/ui/*.cpp)
add_library(paranavphone SHARED platform.cpp ${REPO}/src/main.cpp ${NAVCORE_SRC})
# shim/ first: Arduino.h, SD.h, Preferences.h ... for the phone
target_include_directories(paranavphone PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/shim ${REPO}/src ${NAVCORE})
target_compile_definitions(paranavphone PRIVATE PARANAV_PHONE=1)
target_compile_options(paranavphone PRIVATE -O2 -fexceptions -frtti -Wno-unused-parameter)
target_link_libraries(paranavphone log)
