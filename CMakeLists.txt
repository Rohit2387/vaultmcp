cmake_minimum_required(VERSION 3.18)
project(vaultmcp VERSION 2.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Auto-detect Homebrew OpenSSL on macOS (Apple Silicon & Intel)
if(APPLE AND NOT DEFINED OPENSSL_ROOT_DIR)
    if(EXISTS "/opt/homebrew/opt/openssl@3")
        set(OPENSSL_ROOT_DIR "/opt/homebrew/opt/openssl@3")
    elseif(EXISTS "/usr/local/opt/openssl@3")
        set(OPENSSL_ROOT_DIR "/usr/local/opt/openssl@3")
    endif()
endif()

include(FetchContent)

# 1. JSON (nlohmann/json)
FetchContent_Declare(json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.11.3)

# 2. HTTP/HTTPS client & embedded local Web UI server (cpp-httplib)
FetchContent_Declare(httplib
    GIT_REPOSITORY https://github.com/yhirose/cpp-httplib.git
    GIT_TAG v0.18.1)

# 3. Single-file ZIP/deflate for native .docx and .xlsx parsing (miniz)
FetchContent_Declare(miniz
    GIT_REPOSITORY https://github.com/richgel999/miniz.git
    GIT_TAG 3.0.2)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(json httplib miniz)

find_package(SQLite3 REQUIRED)
find_package(Threads REQUIRED)
find_package(OpenSSL QUIET)

add_executable(vaultmcp src/main.cpp)
target_include_directories(vaultmcp PRIVATE include)
target_link_libraries(vaultmcp PRIVATE
    nlohmann_json::nlohmann_json
    httplib::httplib
    miniz
    SQLite::SQLite3
    Threads::Threads
)

# Enable HTTPS if OpenSSL is available (needed for optional cloud endpoints; local Ollama & UI use HTTP)
if(OpenSSL_FOUND)
    message(STATUS "VaultMCP: OpenSSL found - HTTPS cloud mode enabled (with PrivacyGuard).")
    target_compile_definitions(vaultmcp PRIVATE CPPHTTPLIB_OPENSSL_SUPPORT)
    target_link_libraries(vaultmcp PRIVATE OpenSSL::SSL OpenSSL::Crypto)
else()
    message(STATUS "VaultMCP: OpenSSL not found - building local-only HTTP mode.")
endif()

# Optional: Enable ODBC for Postgres / MySQL / SQL Server / Oracle (-DUSE_ODBC=ON)
option(USE_ODBC "Enable ODBC database connector" OFF)
if(USE_ODBC)
    find_package(ODBC REQUIRED)
    target_compile_definitions(vaultmcp PRIVATE USE_ODBC)
    target_link_libraries(vaultmcp PRIVATE ODBC::ODBC)
endif()

# Unit tests (PrivacyGuard)
include(CTest)
if(BUILD_TESTING)
    add_executable(vaultmcp_tests tests/test_core.cpp)
    target_include_directories(vaultmcp_tests PRIVATE include)
    add_test(NAME vaultmcp_core_tests COMMAND vaultmcp_tests)
endif()
