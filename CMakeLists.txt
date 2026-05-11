cmake_minimum_required(VERSION 3.19)
project(YogaDemo-Plank LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets LinguistTools SerialPort)

qt_standard_project_setup()

qt_add_executable(YogaDemo-Plank
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    mainwindow.ui
    images.qrc
    serialmanager.h serialmanager.cpp
    serialworker.h serialworker.cpp
    SerialConfig.h
    log.h log.cpp
    FrameParser.h FrameParser.cpp
    Preprocessor.h Preprocessor.cpp
    Heatmap2DWidget.h Heatmap2DWidget.cpp
    PlankTimerModel.h PlankTimerModel.cpp
    LocalFramePlayer.h LocalFramePlayer.cpp
)

qt_add_translations(
    TARGETS YogaDemo-Plank
    TS_FILES YogaDemo-Plank_en_US.ts
)

target_link_libraries(YogaDemo-Plank
    PRIVATE
        Qt::Core
        Qt::Widgets
        Qt6::SerialPort
        D:/onnxruntime-win-x64-1.25.1/lib/onnxruntime.lib
)

target_include_directories(YogaDemo-Plank
    PRIVATE
        D:/onnxruntime-win-x64-1.25.1/include
)

target_compile_options(YogaDemo-Plank
    PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/utf-8>
)

add_custom_command(TARGET YogaDemo-Plank POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        D:/onnxruntime-win-x64-1.25.1/lib/onnxruntime.dll
        $<TARGET_FILE_DIR:YogaDemo-Plank>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/plank_timer_cnn_tcn.onnx
        $<TARGET_FILE_DIR:YogaDemo-Plank>
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        ${CMAKE_CURRENT_SOURCE_DIR}/plank_timer_cnn_tcn.onnx.data
        $<TARGET_FILE_DIR:YogaDemo-Plank>
)

include(GNUInstallDirs)

install(TARGETS YogaDemo-Plank
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

qt_generate_deploy_app_script(
    TARGET YogaDemo-Plank
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
