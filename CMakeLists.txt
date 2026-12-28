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
    exporter.h
    exporter.cpp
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
