cmake_minimum_required(VERSION 3.21)

project(Cross920 VERSION 0.5.7)

set(CROSS920_AUTH_TOKEN "" CACHE STRING "Shared bridge authentication token")
if(CROSS920_AUTH_TOKEN STREQUAL "")
    string(RANDOM LENGTH 32 ALPHABET 0123456789abcdef CROSS920_AUTH_TOKEN)
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED True)

option(BUILD_MAC_APP "Build the macOS menu bar proxy app" ${APPLE})
option(BUILD_WINDOWS_PROXY "Build the Windows dinput8 bridge proxy" OFF)
option(BUILD_TESTING "Build Cross920 unit tests" ON)
set(CROSS920_WINDOWS_ARTIFACT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/artifacts" CACHE PATH
    "Directory containing the matching Windows proxy and diagnostic utility")

add_compile_options(-Wall -Wextra -pedantic -Werror)

set(CROSS920_WHEEL_CORE_SOURCES
    src/utilities.cpp
    src/device.cpp
    src/g920_hidpp_codec.cpp
    src/g920_hidpp.cpp
    src/g920_input.cpp
    src/wheel.cpp
)

if(BUILD_MAC_APP)
    add_executable(Cross920 MACOSX_BUNDLE
        ${CROSS920_WHEEL_CORE_SOURCES}
        bridge/macos/bridge_server.cpp
        bridge/macos/crossover_installer.mm
        bridge/macos/main.mm
        bridge/macos/dashboard_view.mm
    )

    target_include_directories(Cross920 PRIVATE
        include
        bridge/include
        bridge/macos
    )

    set_source_files_properties(bridge/macos/main.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(bridge/macos/dashboard_view.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(bridge/macos/crossover_installer.mm PROPERTIES COMPILE_FLAGS "-fobjc-arc")
    set_source_files_properties(bridge/macos/Resources/Cross920.icns PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
    target_sources(Cross920 PRIVATE bridge/macos/Resources/Cross920.icns)
    foreach(DOCUMENT LICENSE.txt THIRD_PARTY_NOTICES.md README.md)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/${DOCUMENT}"
            PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        target_sources(Cross920 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/${DOCUMENT}")
    endforeach()
    foreach(WINDOWS_ARTIFACT dinput8.dll cross920-diag.exe)
        if(EXISTS "${CROSS920_WINDOWS_ARTIFACT_DIR}/${WINDOWS_ARTIFACT}")
            set_source_files_properties("${CROSS920_WINDOWS_ARTIFACT_DIR}/${WINDOWS_ARTIFACT}"
                PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
            target_sources(Cross920 PRIVATE "${CROSS920_WINDOWS_ARTIFACT_DIR}/${WINDOWS_ARTIFACT}")
        endif()
    endforeach()
    set_target_properties(Cross920 PROPERTIES
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/bridge/macos/Info.plist.in
        MACOSX_BUNDLE_ICON_FILE Cross920.icns
        OUTPUT_NAME Cross920
        XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "-"
    )

    target_compile_definitions(Cross920 PRIVATE
        CROSS920_VERSION="${PROJECT_VERSION}"
        CROSS920_AUTH_TOKEN="${CROSS920_AUTH_TOKEN}"
        CROSS920_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
    )
    target_link_libraries(Cross920
        "-framework AppKit"
        "-framework CoreFoundation"
        "-framework IOKit"
    )
    add_custom_command(TARGET Cross920 POST_BUILD
        COMMAND /usr/bin/xattr -cr "$<TARGET_BUNDLE_DIR:Cross920>"
        COMMAND /usr/bin/codesign --force --deep --sign - "$<TARGET_BUNDLE_DIR:Cross920>"
        COMMENT "Applying local ad-hoc signature to Cross920.app")
endif()

if(BUILD_WINDOWS_PROXY)
    add_library(cross920_dinput8 SHARED
        bridge/windows/bridge_client.cpp
        bridge/windows/dinput8_proxy.cpp
    )

    target_include_directories(cross920_dinput8 PRIVATE
        bridge/include
        bridge/windows/include
    )

    set_target_properties(cross920_dinput8 PROPERTIES
        PREFIX ""
        OUTPUT_NAME dinput8
    )

    target_compile_definitions(cross920_dinput8 PRIVATE
        CROSS920_VERSION="${PROJECT_VERSION}"
        CROSS920_AUTH_TOKEN="${CROSS920_AUTH_TOKEN}"
    )
    target_link_options(cross920_dinput8 PRIVATE
        -static
        -static-libgcc
        -static-libstdc++
    )

    target_link_libraries(cross920_dinput8
        dxguid
        ws2_32
    )

    add_executable(cross920_diag bridge/windows/diagnostic.cpp)
    target_link_libraries(cross920_diag dxguid dinput8)
    target_link_options(cross920_diag PRIVATE -static -static-libgcc -static-libstdc++ -municode)
    set_target_properties(cross920_diag PROPERTIES OUTPUT_NAME cross920-diag)
    add_executable(cross920_format_tests tests/data_format_tests.cpp)
    target_include_directories(cross920_format_tests PRIVATE bridge/windows/include)
    target_link_libraries(cross920_format_tests dxguid dinput8)
    target_link_options(cross920_format_tests PRIVATE -static -static-libgcc -static-libstdc++)
endif()

if(BUILD_TESTING AND NOT CMAKE_CROSSCOMPILING)
    enable_testing()
    add_executable(cross920_protocol_tests
        tests/protocol_tests.cpp
        src/g920_hidpp_codec.cpp
    )
    target_include_directories(cross920_protocol_tests PRIVATE include bridge/include)
    add_test(NAME protocol COMMAND cross920_protocol_tests)
    if(APPLE)
        add_executable(cross920_game_profile_tests tests/game_profiles.mm)
        target_include_directories(cross920_game_profile_tests PRIVATE bridge/macos)
        target_compile_definitions(cross920_game_profile_tests PRIVATE CROSS920_VERSION="${PROJECT_VERSION}")
        target_compile_options(cross920_game_profile_tests PRIVATE -fobjc-arc)
        target_link_libraries(cross920_game_profile_tests "-framework Foundation")
        add_test(NAME game_profiles COMMAND cross920_game_profile_tests)
        add_executable(cross920_hardware_probe
            ${CROSS920_WHEEL_CORE_SOURCES}
            tests/hardware_probe.cpp
        )
        target_include_directories(cross920_hardware_probe PRIVATE include)
        target_link_libraries(cross920_hardware_probe
            "-framework CoreFoundation" "-framework IOKit")
        add_executable(cross920_input_probe tests/input_probe.cpp src/device.cpp src/utilities.cpp src/g920_input.cpp)
        target_include_directories(cross920_input_probe PRIVATE include)
        target_link_libraries(cross920_input_probe "-framework CoreFoundation" "-framework IOKit")

        add_executable(cross920_server_integration_tests
            ${CROSS920_WHEEL_CORE_SOURCES}
            bridge/macos/bridge_server.cpp
            tests/server_integration.cpp
        )
        target_include_directories(cross920_server_integration_tests PRIVATE include bridge/include bridge/macos)
        target_compile_definitions(cross920_server_integration_tests PRIVATE
            CROSS920_AUTH_TOKEN="${CROSS920_AUTH_TOKEN}")
        target_link_libraries(cross920_server_integration_tests
            "-framework CoreFoundation" "-framework IOKit")
        add_test(NAME server_integration COMMAND cross920_server_integration_tests)
        set_tests_properties(server_integration PROPERTIES SKIP_RETURN_CODE 77)
    endif()
endif()
