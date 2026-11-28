add_executable(vetka WIN32 MACOSX_BUNDLE
    main.cpp
    MainWindow.cpp MainWindow.h
    RepoPage.cpp RepoPage.h
    Theme.cpp Theme.h
    WelcomePage.cpp WelcomePage.h
)
target_link_libraries(vetka PRIVATE vetka_core Qt6::Widgets)
target_compile_definitions(vetka PRIVATE VETKA_VERSION="${PROJECT_VERSION}")
add_dependencies(vetka vetka-askpass)
