cmake_minimum_required(VERSION 3.16)

project(UzakMasaustu VERSION 0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

if(NOT WIN32)
    message(FATAL_ERROR "UzakMasaustu only supports Windows (Desktop Duplication + Media Foundation).")
endif()

find_package(Qt6 REQUIRED COMPONENTS Quick QuickControls2 Network LinguistTools)

qt_standard_project_setup(REQUIRES 6.10 I18N_TRANSLATED_LANGUAGES tr)

# Content of downloaded design from Figma to Qt or similar
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/importedcontent/CMakeLists.txt")
    add_subdirectory(${CMAKE_CURRENT_LIST_DIR}/importedcontent)
endif()

# When ON, the executable carries a manifest that requires administrator
# rights (release builds only). Normally not needed: the background service
# (installed from the UI) runs as SYSTEM and controls elevated windows, UAC
# and the lock screen. Only useful for portable use without the service.
option(UZM_REQUIRE_ADMIN "Embed a requireAdministrator manifest in release builds" OFF)

qt_add_executable(appUzakMasaustu
    src/main.cpp
)

set(UZM_SOURCES
    src/SelfTest.h src/SelfTest.cpp
    src/common/Protocol.h
    src/common/Auth.h src/common/Auth.cpp
    src/common/MessageChannel.h src/common/MessageChannel.cpp
    src/common/FileTransfer.h src/common/FileTransfer.cpp
    src/common/Identity.h src/common/Identity.cpp
    src/common/Discovery.h src/common/Discovery.cpp
    src/common/Language.h src/common/Language.cpp
    src/common/NetworkInfo.h src/common/NetworkInfo.cpp
    src/media/MfUtil.h
    src/media/ColorConvert.h src/media/ColorConvert.cpp
    src/media/ScreenCapturer.h src/media/ScreenCapturer.cpp
    src/media/H264Encoder.h src/media/H264Encoder.cpp
    src/media/H264Decoder.h src/media/H264Decoder.cpp
    src/host/InputInjector.h src/host/InputInjector.cpp
    src/host/StreamWorker.h src/host/StreamWorker.cpp
    src/host/MediaEndpoint.h
    src/host/LocalMedia.h src/host/LocalMedia.cpp
    src/host/HostCore.h src/host/HostCore.cpp
    src/host/HostService.h src/host/HostService.cpp
    src/service/WinService.h src/service/WinService.cpp
    src/service/AgentMedia.h src/service/AgentMedia.cpp
    src/service/Agent.h src/service/Agent.cpp
    src/service/ServiceHost.h src/service/ServiceHost.cpp
    src/viewer/DecodeWorker.h src/viewer/DecodeWorker.cpp
    src/viewer/ViewerSession.h src/viewer/ViewerSession.cpp
    src/viewer/RemoteView.h src/viewer/RemoteView.cpp
)

qt_add_qml_module(appUzakMasaustu
    URI UzakMasaustu
    SOURCES ${UZM_SOURCES}
    QML_FILES
        qml/Main.qml
        qml/HostPanel.qml
        qml/ConnectPanel.qml
        qml/SessionPage.qml
        qml/PinDialog.qml
        qml/TransferList.qml
        qml/AddressCard.qml
)

target_include_directories(appUzakMasaustu PRIVATE
    src src/common src/media src/host src/viewer src/service
)

# Pixel conversion loops run per frame; keep them optimized even in Debug.
set_source_files_properties(src/media/ColorConvert.cpp PROPERTIES COMPILE_OPTIONS "-O2")

target_compile_definitions(appUzakMasaustu PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0A00 WINVER=0x0A00
)

if(UZM_REQUIRE_ADMIN)
    configure_file(win/UzakMasaustu.rc.in ${CMAKE_CURRENT_BINARY_DIR}/UzakMasaustu.rc @ONLY)
    target_sources(appUzakMasaustu PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:${CMAKE_CURRENT_BINARY_DIR}/UzakMasaustu.rc>
    )
endif()

qt_add_translations(appUzakMasaustu
    TS_FILE_DIR i18n
    TS_FILE_BASE UzakMasaustu
)

# Qt for iOS sets MACOSX_BUNDLE_GUI_IDENTIFIER automatically since Qt 6.1.
set_target_properties(appUzakMasaustu PROPERTIES
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}
    MACOSX_BUNDLE TRUE
    WIN32_EXECUTABLE TRUE
)

target_link_libraries(appUzakMasaustu PRIVATE
    Qt6::Quick
    Qt6::QuickControls2
    Qt6::Network
    d3d11 dxgi
    mfplat mf mfuuid strmiids
    ole32 oleaut32 uuid dxguid
    crypt32 ncrypt advapi32 shell32
)

include(GNUInstallDirs)
install(TARGETS appUzakMasaustu
    BUNDLE DESTINATION .
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
)

# `cmake --install <build> --prefix <dir>` produces a self-contained folder
# (Qt DLLs, QML modules, plugins) that the SYSTEM service can run from.
qt_generate_deploy_qml_app_script(
    TARGET appUzakMasaustu
    OUTPUT_SCRIPT deploy_script
    NO_TRANSLATIONS
)
install(SCRIPT ${deploy_script})
