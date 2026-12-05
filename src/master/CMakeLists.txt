qt_add_executable(nazar-master WIN32
    main.cpp
    computer.h          computer.cpp
    computermanager.h   computermanager.cpp
    computerview.h      computerview.cpp
    remotewindow.h      remotewindow.cpp
    demobroadcaster.h   demobroadcaster.cpp
    filesender.h        filesender.cpp
    keydialog.h         keydialog.cpp
    mainwindow.h        mainwindow.cpp
)
target_link_libraries(nazar-master PRIVATE nazar_common Qt6::Widgets)

install(TARGETS nazar-master RUNTIME DESTINATION bin)
