add_library(nazar_common STATIC
    bytesconv.h
    protocol.h        protocol.cpp
    identity.h        identity.cpp
    peerconnection.h  peerconnection.cpp
    discovery.h       discovery.cpp
    framecodec.h      framecodec.cpp
    screengrabber.h   screengrabber.cpp
    sysinfo.h         sysinfo.cpp
    wol.h             wol.cpp
)
target_include_directories(nazar_common PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(nazar_common PUBLIC
    nazar_core
    Qt6::Core Qt6::Gui Qt6::Network Qt6::Concurrent
)
target_compile_definitions(nazar_common PUBLIC NAZAR_VERSION="${PROJECT_VERSION}")
