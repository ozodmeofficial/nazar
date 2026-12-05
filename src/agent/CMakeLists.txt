qt_add_executable(nazar-agent WIN32
    main.cpp
    agentapp.h        agentapp.cpp
    agentsession.h    agentsession.cpp
    lockscreen.h      lockscreen.cpp
    demoviewer.h      demoviewer.cpp
    inputinjector.h
    platform.h        platform.cpp
    trayicon.h        trayicon.cpp
)
target_link_libraries(nazar-agent PRIVATE nazar_common Qt6::Widgets)

if(WIN32)
    target_sources(nazar-agent PRIVATE inputinjector_win.cpp)
    target_link_libraries(nazar-agent PRIVATE user32)
    target_compile_definitions(nazar-agent PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
elseif(UNIX AND NOT APPLE)
    find_package(X11)
    if(X11_FOUND AND X11_XTest_FOUND)
        target_sources(nazar-agent PRIVATE inputinjector_x11.cpp)
        target_link_libraries(nazar-agent PRIVATE X11::X11 X11::Xtst)
    else()
        message(WARNING "libXtst topilmadi — masofadan boshqarish (klaviatura/sichqoncha) o'chiriladi")
        target_sources(nazar-agent PRIVATE inputinjector_null.cpp)
    endif()
else()
    target_sources(nazar-agent PRIVATE inputinjector_null.cpp)
endif()

install(TARGETS nazar-agent RUNTIME DESTINATION bin)
