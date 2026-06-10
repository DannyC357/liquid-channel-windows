cmake_minimum_required(VERSION 3.20)

project(LiquidChannelModernWindows LANGUAGES CXX)

function(configure_liquid_channel_target target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    target_compile_definitions(${target} PRIVATE
        UNICODE
        _UNICODE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
    )
    target_link_libraries(${target} PRIVATE setupapi advapi32 shell32)

    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /EHsc)
    endif()
endfunction()

# Diagnostic: verifies the driver + opens the device pipes end-to-end.
add_executable(LiquidChannelDiag src/main.cpp)
configure_liquid_channel_target(LiquidChannelDiag)

# Launcher: the end-user entry point. Plants the registry shim the 2010 GUI
# needs on modern Windows, then starts LiquidControl.exe.
add_executable(LiquidChannelLauncher src/main.cpp)
target_compile_definitions(LiquidChannelLauncher PRIVATE LIQUID_CHANNEL_LAUNCHER=1)
configure_liquid_channel_target(LiquidChannelLauncher)

# Inno Setup installer. Build with: cmake --build build --target installer
# (requires Inno Setup 6 + the original Focusrite driver/GUI in extracted/ --
#  see installer/LiquidChannel.iss for the expected paths).
find_program(ISCC_EXECUTABLE NAMES ISCC.exe
    PATHS
        "$ENV{LOCALAPPDATA}/Programs/Inno Setup 6"
        "C:/Program Files (x86)/Inno Setup 6"
        "C:/Program Files/Inno Setup 6"
    DOC "Path to Inno Setup 6 compiler (ISCC.exe)"
)
if(ISCC_EXECUTABLE)
    message(STATUS "Inno Setup compiler: ${ISCC_EXECUTABLE}")
    add_custom_target(installer
        COMMAND "${ISCC_EXECUTABLE}" "/Q"
            "${CMAKE_SOURCE_DIR}/installer/LiquidChannel.iss"
        DEPENDS LiquidChannelDiag LiquidChannelLauncher
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        COMMENT "Compiling installer/LiquidChannel.iss"
        VERBATIM
    )
else()
    message(STATUS "Inno Setup not found - 'installer' target unavailable. "
                   "Install Inno Setup 6 from https://jrsoftware.org/isdl.php")
endif()
