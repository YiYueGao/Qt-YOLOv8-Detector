cmake_minimum_required(VERSION 3.19)
project(yolo_widgets LANGUAGES CXX)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Widgets)


# 保留原开发机默认值，也支持通过 -DOpenCV_DIR 指定其他安装。
if(NOT DEFINED OpenCV_DIR AND EXISTS "D:/Qt/opencv/build/x64/vc16/lib/OpenCVConfig.cmake")
    set(OpenCV_DIR "D:/Qt/opencv/build/x64/vc16/lib" CACHE PATH "OpenCV 配置目录")
endif()
find_package(OpenCV REQUIRED)
include_directories(${OpenCV_INCLUDE_DIRS})

qt_standard_project_setup()

qt_add_executable(yolo_widgets
    WIN32 MACOSX_BUNDLE
    main.cpp
    mainwindow.cpp
    mainwindow.h
    classnames.h
    classnames.cpp
    yolodetector.h
    yolodetector.cpp
    detectthread.h
    detectthread.cpp
    imageviewer.h
    imageviewer.cpp
    exporter.h
    exporter.cpp
)

# qt_add_resources 的目标签名要求 target 已存在，因此放在 qt_add_executable 之后。
qt_add_resources(yolo_widgets "app_resources"
    PREFIX "/"
    BASE "resources"
    FILES
        resources/app.qss
)


# 保证命令行和 Qt Creator 构建使用同一语言标准和源码编码。
target_compile_features(yolo_widgets PRIVATE cxx_std_17)
if(MSVC)
    target_compile_options(yolo_widgets PRIVATE /utf-8)
endif()

target_link_libraries(yolo_widgets
    PRIVATE
        Qt::Core
        Qt::Widgets
        ${OpenCV_LIBS}
)

install(TARGETS yolo_widgets
    BUNDLE DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
)

# 开发运行和安装包都使用 EXE 旁的 models 目录，与工作目录无关。
set(defaultModel "${CMAKE_CURRENT_SOURCE_DIR}/models/yolov8n.onnx")
add_custom_command(TARGET yolo_widgets POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E make_directory "$<TARGET_FILE_DIR:yolo_widgets>/models"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${defaultModel}" "$<TARGET_FILE_DIR:yolo_widgets>/models/yolov8n.onnx"
    VERBATIM
)
install(FILES "${defaultModel}" DESTINATION "${CMAKE_INSTALL_BINDIR}/models")

# Windows 的 OpenCV world 和动态加载的 FFmpeg 插件不由 Qt 部署工具收集。
if(WIN32 AND TARGET opencv_world)
    get_target_property(opencvReleaseDll opencv_world IMPORTED_LOCATION_RELEASE)
    if(opencvReleaseDll AND opencvReleaseDll MATCHES "\\.dll$")
        get_filename_component(opencvBin "${opencvReleaseDll}" DIRECTORY)
        file(GLOB opencvVideoPlugins "${opencvBin}/opencv_videoio_ffmpeg*_64.dll")
        install(FILES "${opencvReleaseDll}" ${opencvVideoPlugins}
                DESTINATION ${CMAKE_INSTALL_BINDIR} CONFIGURATIONS Release)
    endif()
endif()

qt_generate_deploy_app_script(
    TARGET yolo_widgets
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})
