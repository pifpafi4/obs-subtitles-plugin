cmake_minimum_required(VERSION 3.20)
project(obs-subtitles-plugin VERSION 0.1.0 LANGUAGES CXX)

# ---------------------------------------------------------------------------
# Paths (override with -D... on the command line if needed)
# ---------------------------------------------------------------------------
set(OBS_SOURCE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/obs-studio"
    CACHE PATH "obs-studio 33.0.3 source tree (headers only)")
set(OBS_SDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/sdk"
    CACHE PATH "Generated OBS SDK (obsconfig.h + obs.lib)")
set(TINYASR_LIB "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyasr/target/release/tinyasr.lib"
    CACHE FILEPATH "tinyasr Rust static library (MSVC)")
set(OBS_INSTALL_PREFIX "C:/ProgramData/obs-studio"
    CACHE PATH "OBS 33 third-party plugin root (install into <prefix>/plugins/<plugin>)")

# ---------------------------------------------------------------------------
# Plugin module
# ---------------------------------------------------------------------------
add_library(obs-subtitles-plugin MODULE
    src/plugin-main.cpp
    src/channel-registry.cpp
    src/asr-worker.cpp
    src/model-catalog.cpp
    src/asr-filter.cpp
    src/caption-source.cpp
    src/text-render.cpp
    src/font-lookup.cpp
)

target_include_directories(obs-subtitles-plugin PRIVATE
    "${OBS_SDK_DIR}/include"
    "${OBS_SOURCE_DIR}/libobs"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/tinyasr/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/libs"
)

target_compile_features(obs-subtitles-plugin PRIVATE cxx_std_17)

if(MSVC)
    target_compile_options(obs-subtitles-plugin PRIVATE /utf-8 /W3)
    target_compile_definitions(obs-subtitles-plugin PRIVATE NOMINMAX _CRT_SECURE_NO_WARNINGS)
endif()

target_link_libraries(obs-subtitles-plugin PRIVATE
    "${OBS_SDK_DIR}/lib/obs.lib"
    "${TINYASR_LIB}"
    kernel32 ntdll ws2_32 bcrypt advapi32 userenv user32
)

set_target_properties(obs-subtitles-plugin PROPERTIES
    PREFIX ""
    OUTPUT_NAME "obs-subtitles-plugin"
    PDB_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}"
)

# ---------------------------------------------------------------------------
# Install into the OBS 33 modern third-party plugin layout:
#   <prefix>/plugins/<plugin>/<plugin>.dll
#   <prefix>/plugins/<plugin>/data/{locale,models}/...
# with <prefix> = C:/ProgramData/obs-studio on Windows.
# ---------------------------------------------------------------------------
set(OBS_PLUGIN_INSTALL_DIR "${OBS_INSTALL_PREFIX}/plugins/obs-subtitles-plugin")

install(TARGETS obs-subtitles-plugin
    RUNTIME DESTINATION "${OBS_PLUGIN_INSTALL_DIR}"
    LIBRARY DESTINATION "${OBS_PLUGIN_INSTALL_DIR}")

install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/data/obs-plugins/obs-subtitles-plugin/"
    DESTINATION "${OBS_PLUGIN_INSTALL_DIR}/data")
