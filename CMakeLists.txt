cmake_minimum_required(VERSION 3.16)
project(easytracker LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Threads REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(SQLite3 REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(LIBCURL REQUIRED IMPORTED_TARGET libcurl)

add_executable(easytracker
    src/main.cpp
    src/app.hpp
    src/models.hpp
)

target_link_libraries(easytracker PRIVATE
    SQLite::SQLite3
    PkgConfig::LIBCURL
    OpenSSL::SSL
    OpenSSL::Crypto
    Threads::Threads
)
