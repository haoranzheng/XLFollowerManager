# SKSE Plugin Template with CommonLibSSE-NG

# Download CommonLibSSE-NG
# Since git access might be restricted, please download the zip file and extract it to extern/CommonLibSSE-NG
# URL: https://github.com/CharmedBaryon/CommonLibSSE-NG

cmake_minimum_required(VERSION 3.20)

project(XLFollowerManager
    VERSION 1.0.0
    LANGUAGES CXX
)

# --- CommonLibSSE Configuration ---
set(SKSE_SUPPORT_SE ON CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_AE ON CACHE BOOL "" FORCE)
set(SKSE_SUPPORT_VR OFF CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_SE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_AE ON CACHE BOOL "" FORCE)
set(ENABLE_SKYRIM_VR OFF CACHE BOOL "" FORCE)

# Force Disable Tests (CommonLibSSE-NG uses these flags)
set(BUILD_TESTS OFF CACHE BOOL "Build tests" FORCE)
set(COMMONLIBSSE_BUILD_TESTS OFF CACHE BOOL "Build CommonLibSSE tests" FORCE)

# Fix for missing spdlog
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/extern/spdlog")
set(spdlog_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/spdlog" CACHE PATH "Path to spdlog config" FORCE)
set(SPDLOG_USE_STD_FORMAT ON CACHE BOOL "" FORCE)
add_compile_definitions(SPDLOG_USE_STD_FORMAT)
add_subdirectory("${CMAKE_CURRENT_SOURCE_DIR}/extern/spdlog")

# Fix for missing Catch2 (needed if tests are forced on by CommonLibSSE)
list(APPEND CMAKE_PREFIX_PATH "${CMAKE_CURRENT_SOURCE_DIR}/extern/Catch2")
list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/extern/Catch2") # Add this for include(Catch)
set(Catch2_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/Catch2" CACHE PATH "Path to Catch2 config" FORCE)

# Fix for missing rapidcsv
set(RAPIDCSV_INCLUDE_DIRS "${CMAKE_CURRENT_SOURCE_DIR}/extern/rapidcsv/src" CACHE PATH "Path to rapidcsv headers" FORCE)

# Set C++ Standard
set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
    add_compile_options(/utf-8 /Zc:char8_t-)
    add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
endif()

# Check if CommonLibSSE-NG exists
set(COMMONLIBSSE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/extern/CommonLibSSE-NG")
if(NOT EXISTS "${COMMONLIBSSE_ROOT}/CMakeLists.txt")
    message(FATAL_ERROR "CommonLibSSE-NG not found at ${COMMONLIBSSE_ROOT}. Please download it from GitHub (https://github.com/CharmedBaryon/CommonLibSSE-NG) and extract it to extern/CommonLibSSE-NG.")
endif()

# Add Subdirectory
add_subdirectory(extern/directxtk)
add_library(directxtk::directxtk ALIAS DirectXTK)
add_library(Microsoft::DirectXTK ALIAS DirectXTK)
add_subdirectory("${COMMONLIBSSE_ROOT}" CommonLibSSE)

# Include CommonLibSSE Helper
include("${COMMONLIBSSE_ROOT}/cmake/CommonLibSSE.cmake")

# --- Plugin Configuration ---

# Fix for missing spdlog
# Ensure we can find the local spdlog
set(spdlog_DIR "${CMAKE_CURRENT_SOURCE_DIR}/extern/spdlog" CACHE PATH "Path to spdlog config")

add_commonlibsse_plugin(${PROJECT_NAME}
    VERSION 1.0.0
    AUTHOR "Unknown"
    EMAIL "unknown@example.com"
    MINIMUM_SKSE_VERSION 2.0.0
    SOURCES
        src/main.cpp
        src/FollowerManager.cpp
        src/Config.cpp
        src/Translation.cpp
        src/CombatAI.cpp
        src/FollowerMovementManager.cpp
        src/MultiFollowerManager.cpp
        src/Hooks.cpp
        src/PCH.h
        extern/SKSEMenuFramework/imgui/imgui.cpp
        extern/SKSEMenuFramework/imgui/imgui_draw.cpp
        extern/SKSEMenuFramework/imgui/imgui_tables.cpp
        extern/SKSEMenuFramework/imgui/imgui_widgets.cpp
)

target_precompile_headers(${PROJECT_NAME} PRIVATE src/PCH.h)

# Include Directories
target_include_directories(${PROJECT_NAME} PRIVATE
    src
    include
    "${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/extern/SKSEMenuFramework/imgui"
    "${CMAKE_CURRENT_SOURCE_DIR}/extern/spdlog/include"
)

# Link Libraries
target_link_libraries(${PROJECT_NAME} PRIVATE 
    CommonLibSSE::CommonLibSSE
    spdlog::spdlog
    DirectXTK
)

# Standard Compile Options
target_compile_features(${PROJECT_NAME} PUBLIC cxx_std_23)
target_compile_definitions(${PROJECT_NAME} PRIVATE 
    SKSE_SUPPORT_XBYAK
    SPDLOG_ACTIVE_LEVEL=SPDLOG_LEVEL_INFO
)

if(MSVC)
    # Enable PDB generation in Release mode
    target_compile_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:/Zi>)
    target_link_options(${PROJECT_NAME} PRIVATE $<$<CONFIG:Release>:/DEBUG> $<$<CONFIG:Release>:/OPT:REF> $<$<CONFIG:Release>:/OPT:ICF>)
endif()
