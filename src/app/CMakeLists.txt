add_executable(vetka WIN32 MACOSX_BUNDLE
    AuthorDialog.cpp AuthorDialog.h
    main.cpp
    CloneDialog.cpp CloneDialog.h
    ConflictEditor.cpp ConflictEditor.h
    DeviceLoginDialog.cpp DeviceLoginDialog.h
    DiffView.cpp DiffView.h
    FileHistoryView.cpp FileHistoryView.h
    GitFlowDialog.cpp GitFlowDialog.h
    HistoryView.cpp HistoryView.h
    RebasePlanView.cpp RebasePlanView.h
    HostingClient.cpp HostingClient.h
    Icons.cpp Icons.h
    MainWindow.cpp MainWindow.h
    NewPullRequestDialog.cpp NewPullRequestDialog.h
    PullRequestsView.cpp PullRequestsView.h
    RepoListDelegate.cpp RepoListDelegate.h
    RepoPage.cpp RepoPage.h
    Shortcuts.cpp Shortcuts.h
    SettingsDialog.cpp SettingsDialog.h
    Theme.cpp Theme.h
    WelcomePage.cpp WelcomePage.h
)
target_link_libraries(vetka PRIVATE vetka_core Qt6::Concurrent Qt6::Widgets)
target_compile_definitions(vetka PRIVATE VETKA_VERSION="${PROJECT_VERSION}")
add_dependencies(vetka vetka-askpass)

# --- Icon -------------------------------------------------------------------------------------
set(VETKA_RESOURCES ${PROJECT_SOURCE_DIR}/resources)

# Compiled into the program; used for the window and taskbar icon on every system.
qt_add_resources(vetka "icons"
    PREFIX "/icons"
    BASE ${VETKA_RESOURCES}/icons
    FILES
        ${VETKA_RESOURCES}/icons/vetka-16.png
        ${VETKA_RESOURCES}/icons/vetka-24.png
        ${VETKA_RESOURCES}/icons/vetka-32.png
        ${VETKA_RESOURCES}/icons/vetka-48.png
        ${VETKA_RESOURCES}/icons/vetka-64.png
        ${VETKA_RESOURCES}/icons/vetka-128.png
        ${VETKA_RESOURCES}/icons/vetka-256.png
        ${VETKA_RESOURCES}/icons/vetka-512.png
)

if(WIN32)
    # The icon of the .exe file itself.
    target_sources(vetka PRIVATE ${VETKA_RESOURCES}/vetka.rc)
elseif(APPLE)
    # The icon of the .app bundle in Finder and the Dock.
    target_sources(vetka PRIVATE ${VETKA_RESOURCES}/icons/vetka.icns)
    set_source_files_properties(${VETKA_RESOURCES}/icons/vetka.icns
        PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    set_target_properties(vetka PROPERTIES
        MACOSX_BUNDLE_BUNDLE_NAME "Vetka"
        MACOSX_BUNDLE_GUI_IDENTIFIER "io.github.rubinnick.vetka"
        MACOSX_BUNDLE_ICON_FILE "vetka.icns"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}")
    # git starts the password helper from the folder of the program, so it has to sit inside the
    # .app bundle next to the main program.
    add_custom_command(TARGET vetka POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:vetka-askpass> $<TARGET_FILE_DIR:vetka>)
else()
    # Linux desktops find the icon and the launcher entry in these standard folders.
    include(GNUInstallDirs)
    install(TARGETS vetka vetka-askpass RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${VETKA_RESOURCES}/vetka.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
    install(FILES ${VETKA_RESOURCES}/icons/vetka.svg
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
    install(FILES ${VETKA_RESOURCES}/icons/vetka-256.png
        DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/256x256/apps RENAME vetka.png)
endif()

if(WIN32)
    # "cmake --install" collects the two programs and the Visual C++ runtime DLLs in one flat
    # folder. The packaging step then adds the Qt DLLs with windeployqt (see packaging/README.md).
    install(TARGETS vetka vetka-askpass RUNTIME DESTINATION .)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION .)
    include(InstallRequiredSystemLibraries)
endif()
