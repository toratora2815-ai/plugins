cmake_minimum_required(VERSION 3.22)
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "")
project(IdeaCatcherLauncher VERSION 1.0.1 LANGUAGES C CXX OBJCXX)

# 既存のアプリと同じ形式でバンドルを作る。常駐処理は AppKit のみ。
include(FetchContent)
FetchContent_Declare(JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG 8.0.15
    GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)

juce_add_gui_app(IdeaCatcherLauncher
    PRODUCT_NAME "Idea Catcher Launcher"
    COMPANY_NAME "MyPlugins"
    BUNDLE_ID com.myplugins.ideacatcherlauncher
    PLIST_TO_MERGE [[<plist version="1.0"><dict>
      <key>LSUIElement</key><true/>
      <key>CFBundleDevelopmentRegion</key><string>ja</string>
    </dict></plist>]])
target_sources(IdeaCatcherLauncher PRIVATE Source/Main.mm)
target_compile_options(IdeaCatcherLauncher PRIVATE -fobjc-arc)
target_link_libraries(IdeaCatcherLauncher PRIVATE "-framework AppKit" "-framework ServiceManagement")
