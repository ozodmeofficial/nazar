add_library(nazar_core STATIC
    crypto.h        crypto.cpp
    classkey.h      classkey.cpp
    handshake.h     handshake.cpp
    securechannel.h securechannel.cpp
)
target_include_directories(nazar_core PUBLIC ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(nazar_core PUBLIC OpenSSL::Crypto)
set_target_properties(nazar_core PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(MSVC)
    target_compile_options(nazar_core PRIVATE /W4)
else()
    target_compile_options(nazar_core PRIVATE -Wall -Wextra -Wpedantic)
endif()
