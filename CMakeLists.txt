cmake_minimum_required(VERSION 3.21)
project(hayai VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Qt6 6.7 REQUIRED COMPONENTS Network Quick QuickControls2 Test)
qt_standard_project_setup(REQUIRES 6.7)
if(QT_KNOWN_POLICY_QTP0004)
    qt_policy(SET QTP0004 NEW)
endif()

qt_add_executable(hayai src/main.cpp src/jsdata.cpp src/net.cpp src/resolver.cpp src/site.cpp src/downloads.cpp
                  src/backup.cpp src/finder.cpp)
# The player and the saving of downloads differ per platform; see the top of each file.
if(ANDROID)
    # 1.2.3 becomes 10203: Android only installs an update with a higher number.
    math(EXPR version_code "${PROJECT_VERSION_MAJOR} * 10000 + ${PROJECT_VERSION_MINOR} * 100 + ${PROJECT_VERSION_PATCH}")
    # player.h listed so moc sees it; player.cpp, which would bring it in, is the desktop one
    target_sources(hayai PRIVATE src/player.h src/platform_unix.cpp src/player_android.cpp src/downloads_android.cpp src/hlsfetch.cpp)
    set_target_properties(hayai PROPERTIES QT_ANDROID_PACKAGE_SOURCE_DIR ${CMAKE_CURRENT_SOURCE_DIR}/android
                                           QT_ANDROID_VERSION_NAME ${PROJECT_VERSION} QT_ANDROID_VERSION_CODE ${version_code})
    # Qt's networking needs OpenSSL on Android; HAYAI_ANDROID_OPENSSL points at KDAB's android_openssl.
    set_property(TARGET hayai APPEND PROPERTY QT_ANDROID_EXTRA_LIBS
                 ${HAYAI_ANDROID_OPENSSL}/ssl_3/${CMAKE_ANDROID_ARCH_ABI}/libcrypto_3.so ${HAYAI_ANDROID_OPENSSL}/ssl_3/${CMAKE_ANDROID_ARCH_ABI}/libssl_3.so)
    target_link_options(hayai PRIVATE -Wl,-z,max-page-size=16384) # newer phones have 16 KB pages
elseif(WIN32)
    target_sources(hayai PRIVATE src/platform_win.cpp src/player.cpp src/downloads_desktop.cpp data/hayai.rc)
    set_target_properties(hayai PROPERTIES WIN32_EXECUTABLE TRUE OUTPUT_NAME Hayai)
else()
    target_sources(hayai PRIVATE src/platform_unix.cpp src/player.cpp src/downloads_desktop.cpp)
endif()
set_source_files_properties(qml/Theme.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)
qt_add_qml_module(hayai
    URI Hayai
    VERSION 1.0
    SOURCES src/backend.h src/backend.cpp
    QML_FILES qml/Main.qml qml/Theme.qml qml/Poster.qml qml/Segmented.qml qml/PillButton.qml
              qml/HomePage.qml qml/SearchPage.qml qml/ShowPage.qml qml/SettingsPopup.qml
              qml/DownloadPopup.qml qml/DownloadsPage.qml qml/MyShowsPage.qml
              qml/BrowsePage.qml qml/FilterPill.qml)
# Compiled QML uses private parts of Qt that distributions name differently, and the program wouldn't start there.
set_target_properties(hayai PROPERTIES QT_QMLCACHEGEN_ARGUMENTS "--only-bytecode")
target_compile_definitions(hayai PRIVATE HAYAI_VERSION="${PROJECT_VERSION}")
target_include_directories(hayai PRIVATE src)
target_compile_options(hayai PRIVATE -Wall -Wextra)
target_link_libraries(hayai PRIVATE Qt6::Network Qt6::Quick Qt6::QuickControls2)

if(ANDROID)
    return()
endif()

enable_testing()
qt_add_executable(test_parsing tests/test_parsing.cpp src/jsdata.cpp src/resolver.cpp src/net.cpp
                  src/backup.cpp src/site.cpp src/hlsfetch.cpp)
target_include_directories(test_parsing PRIVATE src)
target_link_libraries(test_parsing PRIVATE Qt6::Network Qt6::Test)
add_test(NAME parsing COMMAND test_parsing)

install(TARGETS hayai DESTINATION lib/hayai)
install(PROGRAMS data/hayai.sh DESTINATION bin RENAME hayai)
install(FILES data/hayai.desktop DESTINATION share/applications)
install(FILES data/hayai.svg DESTINATION share/icons/hicolor/scalable/apps)
install(FILES LICENSE THIRD-PARTY-NOTICES.md DESTINATION share/licenses/hayai)
