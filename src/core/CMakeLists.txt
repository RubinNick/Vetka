# The core library holds all Git logic and has no UI code, so it can be tested on its own.
add_library(vetka_core STATIC
    Accounts.cpp Accounts.h
    Author.cpp Author.h
    AskpassBroker.cpp AskpassBroker.h
    AskpassProtocol.h
    FileHistory.cpp FileHistory.h
    GitContext.cpp GitContext.h
    GitFlow.cpp GitFlow.h
    GitExecutable.cpp GitExecutable.h
    GitOperation.cpp GitOperation.h
    GitTypes.h
    Conflict.cpp Conflict.h
    DeviceLogin.cpp DeviceLogin.h
    History.cpp History.h
    Patch.cpp Patch.h
    PullRequests.cpp PullRequests.h
    RebasePlan.cpp RebasePlan.h
    RepoQueue.cpp RepoQueue.h
    RepoRegistry.cpp RepoRegistry.h
    RepoScanner.cpp RepoScanner.h
    SshSettings.cpp SshSettings.h
    StatusParser.cpp StatusParser.h
)
target_include_directories(vetka_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/..)
target_link_libraries(vetka_core PUBLIC Qt6::Core Qt6::Network)
