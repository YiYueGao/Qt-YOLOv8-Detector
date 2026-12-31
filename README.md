# YOLOv8 本地检测工具

Windows x64 桌面工具，使用 Qt 6 Widgets 和 OpenCV DNN，在本机检测图片、图片文件夹、视频和默认摄像头。

## 使用发布包

1. 解压整个发布包，保留 `bin`、`plugins` 等目录的相对位置。若目标电脑尚未安装适用的 Microsoft Visual C++ x64 运行库，先运行包内的 `bin/vc_redist.x64.exe`，或者从 [Microsoft 官方页面](https://learn.microsoft.com/zh-cn/cpp/windows/latest-supported-vc-redist) 安装最新版 x64 运行库。
2. 双击 `bin/yolo_widgets.exe`。程序会自动选中随包提供的 `bin/models/yolov8n.onnx`，可直接打开输入开始检测。点击「选择模型」可为后续任务改用其他 `.onnx` 文件；默认文件缺失时也可以手动选择。当前支持 640×640 输入、输出为 `[1, 4 + 类别数, 候选框数]` 的检测模型。
3. 按需选择「图片：仅预览」「图片：保存 PNG + CSV」或「图片：保存 PNG + JSON」。启用导出后可直接打开图片或图片文件夹，默认输出到用户的「文档」目录下的 `YOLO Results`，目录在首次启动导出任务时创建。也可以点击「选择输出目录」改用其他位置；仅预览不会写盘。每个任务会在输出目录新建子目录，原图不覆盖。视频和摄像头仅预览。
4. 打开输入。拖动置信度或 NMS（非极大值抑制）滑块即可预览新的筛选结果，默认分别为 `0.25` 和 `0.45`。置信度越高越容易滤掉低分框；NMS 越低越容易去掉重叠框。视频正在推理时，在该帧完成时应用最新的阈值；暂停或处理结束后，可对最后一帧直接重筛，无须再次推理。

路径选择在本次打开软件期间可复用；更换模型或输出目录只影响新任务。批量导出使用每张图片处理时的阈值；暂停或处理完成后拖滑块只改变预览，不重写已经收集或保存的结果。模型旁若有 `classes.txt`，可提供类别名称；数量不匹配时告警一次并回退为类别编号。

## 编译 Windows x64 Release

准备支持 C++17 的 MSVC x64 工具链、CMake 3.19 或更高版本、Qt 6.5 或更高版本的 MSVC x64 Widgets 套件，以及 OpenCV 4.11.0 Windows x64 预编译包。本项目验证环境为 Qt 6.12.1、MSVC x64、Qt Creator 自带的 CMake 与 JOM（并行构建工具）。

### Qt Creator

打开根目录的 `CMakeLists.txt`，选用 MSVC x64 Qt 套件和 **Release** 构建配置。在 CMake 配置中设置 `OpenCV_DIR` 为包含 `OpenCVConfig.cmake` 的目录，例如 `D:/Qt/opencv/build/x64/vc16/lib`。构建后，如果直接从构建目录运行，在 Qt Creator 的运行环境 `PATH` 中加上 `D:\Qt\opencv\build\x64\vc16\bin`；也可以按下一节部署，不改系统环境变量。

### 命令行

打开 Visual Studio 的 **x64 Native Tools Command Prompt**（`cmd`），进入源码根目录。以下路径按本机安装位置替换：

```bat
set "CMAKE=D:\Qt\Tools\CMake_64\bin\cmake.exe"
set "QT_ROOT=D:\Qt\6.12.1\msvc2022_64"
set "JOM=D:\Qt\Tools\QtCreator\bin\jom\jom.exe"
set "OPENCV_CONFIG=D:\Qt\opencv\build\x64\vc16\lib"
"%CMAKE%" -S . -B build/release -G "NMake Makefiles JOM" ^
  -DCMAKE_MAKE_PROGRAM="%JOM%" -DCMAKE_BUILD_TYPE=Release ^
  -DCMAKE_PREFIX_PATH="%QT_ROOT%" -DOpenCV_DIR="%OPENCV_CONFIG%"
"%CMAKE%" --build build/release
```

若只在开发机试运行，可临时设置 `PATH` 后启动构建产物：

```bat
set "PATH=%QT_ROOT%\bin;%OPENCV_CONFIG%\..\bin;%PATH%"
build\release\yolo_widgets.exe
```

## Release 打包与 DLL 清单

在刚才的同一个 x64 命令行中，将 Release 安装到一个干净目录，避免混入 Debug 或上次发布留下的文件：

```bat
"%CMAKE%" --install build/release --config Release --prefix build/package-release
```

Qt DLL、插件和 `qt.conf` 由 Qt 的部署工具生成，OpenCV 的 Release DLL 和视频插件由 CMake 复制。打包时压缩整个 `build/package-release`，不要只复制 EXE。用 Qt 6.12.1 / OpenCV 4.11.0 生成的实际布局如下：

| 位置 | 保留内容 |
| --- | --- |
| `bin/` | `yolo_widgets.exe`、`qt.conf` |
| `bin/models/` | `yolov8n.onnx`（启动时自动选中的默认模型） |
| `bin/` | Qt：`Qt6Core.dll`、`Qt6Gui.dll`、`Qt6Widgets.dll`、`Qt6Network.dll`、`Qt6Svg.dll` |
| `bin/` | OpenCV：`opencv_world4110.dll`；支持 FFmpeg 视频解码的 `opencv_videoio_ffmpeg4110_64.dll` |
| `bin/` | 本次 Qt 部署收集的图形组件：`opengl32sw.dll`、`d3dcompiler_47.dll`、`dxcompiler.dll`、`dxil.dll` |
| `bin/` | `vc_redist.x64.exe`（MSVC x64 运行库安装程序，不是 DLL；目标机需安装一次，若已安装适用版本可跳过） |
| `plugins/platforms/` | `qwindows.dll`（Windows 平台插件，启动必需） |
| `plugins/` 其他子目录 | `generic/qtuiotouchplugin.dll`、`iconengines/qsvgicon.dll`、`imageformats/qgif.dll`、`imageformats/qico.dll`、`imageformats/qjpeg.dll`、`imageformats/qsvg.dll`、`networkinformation/qnetworklistmanager.dll`、`styles/qmodernwindowsstyle.dll`、`tls/qcertonlybackend.dll`、`tls/qschannelbackend.dll` |
| `translations/` | Qt 部署工具生成的 `.qm` 翻译文件，按原目录保留 |

换用其他 Qt 安装时，以该版本部署工具生成的清单为准。Release 包不带 `Qt6Cored.dll`、`qwindowsd.dll` 或 `opencv_world4110d.dll` 等 Debug DLL。不要从系统目录手抄运行库 DLL，优先使用官方运行库安装程序。若另附模型，请保留其来源和许可说明，并在程序里手动选择模型文件。

发布前在不含 Qt/OpenCV 开发路径的环境或干净 Windows x64 机器上，依次检查启动、选择模型、单图调参、PNG + CSV/JSON 导出、视频暂停／继续和关闭窗口。摄像头功能需要真实设备及 Windows 桌面应用摄像头权限。
