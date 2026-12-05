cmake_minimum_required(VERSION 3.21)
project(Nazar VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(NAZAR_BUILD_APPS  "Qt ilovalarini (agent + master) yig'ish" ON)
option(NAZAR_BUILD_TESTS "Core testlarini yig'ish" ON)

find_package(OpenSSL 3.0 REQUIRED)

add_subdirectory(src/core)

if(NAZAR_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

if(NAZAR_BUILD_APPS)
    find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network Concurrent)
    qt_standard_project_setup()
    add_subdirectory(src/common)
    foreach(app agent master)
        if(EXISTS ${PROJECT_SOURCE_DIR}/src/${app}/CMakeLists.txt)
            add_subdirectory(src/${app})
        endif()
    endforeach()
endif()
