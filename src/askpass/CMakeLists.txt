# Small helper that git and ssh start when they need a password, passphrase or host key answer.
add_executable(vetka-askpass main.cpp)
target_link_libraries(vetka-askpass PRIVATE vetka_core)
