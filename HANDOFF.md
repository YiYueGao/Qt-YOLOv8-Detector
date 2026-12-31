# HANDOFF — yolo_widgets 交接文档

> 更新日期：2026-12-30（阶段4 UI 重构收尾）。长期硬约束与代码风格见 `AGENTS.md`。
> 最新状态见“阶段4收尾记录”；下方阶段3/1/2记录保留作历史与回归参考。

## 阶段4收尾记录（现代浅色卡片风 UI）

- **范围**：本次只改界面布局/样式、显示控件与只读遥测信号；未改 `YoloDetector` / `classnames` / `Exporter` 的算法、数值路径、模型与 `classes.txt` 规则、四类输入行为和 CSV/JSON 导出格式。`DetectThread` 的线程结构、暂停/停止协议、`atomic` 停止和 `wait()` 清理未动。
- **界面结构**：`main.cpp` 使用 Fusion 样式、Microsoft YaHei UI/Segoe UI 13px，并加载编译进程序的 `:/app.qss`（源文件 `resources/app.qss`）。顶部 header 显示应用标题、副标题、当前模型名胶囊和状态胶囊（Ready / Running / Paused / Stopped / Error）；左侧为 316px 宽、透明无边框的可滚动 `QScrollArea`，内含“输入源”“模型与输出”“推理参数”三张白色圆角卡片；右侧为 `ImageViewer` 深色圆角画布；底部为进度面板、五个指标块（FPS、检测数量、预处理/推理/后处理 ms）和状态文字。为遵守“不新增原工程不存在的功能”，未添加“打开输出目录 / 保存标注图复选框 / 保存当前帧”等原代码里没有的控件；保留实际存在的“图片导出模式”下拉（仅预览 / PNG + CSV / PNG + JSON）。
- **ImageViewer**：新增 `imageviewer.h` / `imageviewer.cpp`，是只读的 `QWidget` 子类，提供 `setImage(const QImage&)`、`clearImage()`、`hasImage()`、`image()`。`paintEvent` 绘制 `#0B1220` 圆角画布、按 KeepAspectRatio 居中抗锯齿显示图像、右上角分辨率胶囊和无图占位文案；不持有缩放缓存、不做推理、不额外深拷贝像素。跨线程 `QImage` 深拷贝仍由 `matToQImage()` 的 `img.copy()` 保证；窗口 resize 只触发重绘。未给画布加 `QGraphicsDropShadowEffect`。
- **样式**：`QFrame#card` 白底、14px 圆角、1px `#E4E9F2` 边框；卡片标题 14px 半粗，指标数字 18px 半粗；QPushButton / QLineEdit / QComboBox / QSlider / QScrollBar / QProgressBar 均有统一浅色样式及 hover / pressed / focus / disabled 状态；不使用 QGroupBox。输入源为 2x2 按钮网格加红色 `#danger` 停止按钮；模型路径、输出目录和类别提示继续用只读文本显示，保留原浏览/选择逻辑；置信度/NMS 数值标签与运行中重筛连接保持原样。
- **遥测信号**：`detectthread.h` 在原有 6 个信号后追加 `progressUpdated(int current, int total)` 与 `metricsUpdated(double fps, int detections, double preMs, double inferMs, double postMs)`；原有 `frameReady(QImage)`、`statsUpdated(QString)`、`errorOccurred(QString)` 签名与语义不变。批量图片按已处理张数回报进度（坏图也推进），视频读取 `CAP_PROP_FRAME_COUNT` 尽力值（未知时 total=0），摄像头为 0/0；图片类输入 `fps < 0`，界面显示 `--`。所有新增 emit 都在原 worker 循环中且不持锁；主线程只通过信号更新标签和调用 `ImageViewer::setImage()`。
- **主窗口状态**：保留全部既有按钮/槽连接；新增 `progressUpdated → onProgress`、`metricsUpdated → onMetrics`。`launchTask` 负责清空上一帧、重置进度/指标；`previewAvailable` 只在没有错误时收束为 Stopped；`onError` 用 `m_hasError` 防止后续预览信号把 Error 胶囊覆盖。停止按钮的语义与原来一致：运行中点击是暂停（Paused，可继续/重新开始），暂停后再次点击“结束任务”才终止并清理线程；单图和批量图片处理完成后显示的“结束预览”也保留。
- **修改文件**：`CMakeLists.txt`（加入 imageviewer 源文件；`qt_add_resources` 必须在 `qt_add_executable` 之后）、`main.cpp`（Fusion/字体/QSS）、`mainwindow.h/.cpp`、`detectthread.h/.cpp`；新增 `imageviewer.h/.cpp`、`resources/app.qss`；新增验收截图 `docs/ui-preview.png`。未修改 `yolodetector.*`、`classnames.*`、`exporter.*`、`tests/smoke.cpp`、`models/`。
- **构建验证（2026-12-30）**：使用 Qt 6.12.1 MSVC2022 64bit 与 OpenCV 4.11，沿用 NMake Makefiles 独立构建目录 `verify-build-nmake`；`cmake --build verify-build-nmake --config Debug` 成功，编译 0 error、0 warning。独立验证目录仅用于验收，不替代 Qt Creator 的既有构建目录。
- **回归结果**：
  - 无 Qt `tests/smoke.cpp` 重新编译运行通过（DONE）；狗图仍为 `dog: 0.84`（id=16），box `(134,92 202x233)`，缓存位级一致；阈值升高/降低、NMS 覆盖与类别文件缺失/不匹配/正常加载均通过。
  - UI 狗图：`dog: 0.84`、当前画面 1 个框、检测数量 1、预处理/推理/后处理均有数值；置信度 0.25→0.95 时框消失且指标不变，回到 0.25 后恢复；NMS 0.45→1.00 时额外重叠框出现（当前画面 9 个框），回到 0.45 后恢复为 1 个框。
  - 文件夹：8 张批量图片完成，进度 8 / 8，成功 8 跳过 0，检测数量与耗时刷新；临时 24 张批次在运行中关闭的线程测试中显示 Running。文件夹没有原有每秒 FPS 统计，因此按已批准方案 FPS 显示 `--`，不伪造数值。
  - 视频：12 帧合成 AVI 完整播放，进度 12 / 12，FPS 2.4，检测数量 1，pre 16.5ms / infer 380.3ms / post 9.3ms（Debug 实测代表性数值）；运行中点击停止进入 Paused（8 / 12，继续/重新开始可见），点击结束任务后回到 Stopped、进度面板隐藏、线程/窗口均正常退出。
  - 摄像头：本机没有可用实体摄像头，点击后现有中文错误弹窗（“无法打开默认摄像头…”）和 Error 胶囊正常出现；未能验证真实摄像头帧流。
  - 导出/选择：PNG + CSV 与 PNG + JSON 各实际生成独立子目录；PNG、CSV（`test.jpg,16,dog,0.853882...,134,92,202,233` 格式）与 JSON（文件名/路径/类别/置信度/像素框）均有内容。选择输出目录、模型文件（切换到源码 `models/yolov8n.onnx` 后重新检测仍为 dog: 0.84）、切换导出模式均生效。
  - 窗口与退出：拖动到紧凑尺寸（约 1046×713）和最大化（1920×1032）后左侧保持可滚动、画布等比居中且不拉伸；运行中批量任务的关闭测试用临时验收 harness 关闭正式主窗口，进程 exit 0，stderr 只有 harness 状态行，无 `QThread: Destroyed while thread is still running`。CUA 实际操作的主窗口关闭后也无残留进程/窗口；空载日志化实例退出时 stdout/stderr 为空。
- **验收环境限制**：Debug 配置实测；Release 未在本阶段重新构建。实体摄像头和真实硬件帧率仍受本机设备条件限制。临时验收脚本、测试媒体、日志及独立验证构建目录已清理，仅保留 `docs/ui-preview.png` 作为界面参考截图。

## 默认模型与输出目录补充

- 默认输出到用户「文档」下的 `YOLO Results`，界面直接显示路径，也可手动改选；取消保留当前目录。仅在启动图片导出时创建目录，纯预览不写盘；无法创建时弹窗提示更换目录。Debug、Release 构建和安装通过，已确认发布版启动时显示默认输出路径。

- 启动时从可执行文件旁的 `models/yolov8n.onnx` 自动预选默认模型，实际加载仍由检测线程在启动任务时执行。「选择模型」可覆盖本次选择；取消不改变当前模型。默认文件缺失时提示手动选择。
- CMake 在构建后将模型复制到可执行文件旁，并将模型安装至发布包的 `bin/models/`。Debug、Release 构建及 Release 安装已通过；从其他工作目录启动发布版，确认窗口自动显示默认模型路径。

## 阶段3收尾记录

- **任务设置**：主窗口手动选择 ONNX 模型和输出目录，取消对话框不改变原选择。模型路径不再硬编码；只有单图/文件夹启用导出时才需要输出目录。运行中的任务固定使用启动时的模型和输出目录，暂停后重新开始沿用原任务路径。
- **实时阈值**：置信度/NMS 滑块默认 `0.25/0.45`。原有 `DetectThread` 缓存最近一帧和原始推理结果；暂停或处理结束后仍可重筛，读帧结束先释放视频/摄像头设备。预览使用同一个线程，退出仍走 stop→wait→deleteLater。批量导出保留各张图片处理时的阈值，预览重筛不会重写导出。
- **错误提示**：模型加载、推理、输入和导出失败经 `errorOccurred` 弹出中文提示；缺少模型或导出目录由主窗口直接提示。批量坏图跳过，类别数不符仍只记录一次警告并回退类别 ID。模型由 `QFile` 读取后传给无 Qt 检测器，避免中文模型路径经过 OpenCV 窄字符接口。
- **构建和发布**：见 `README.md`；支持通过 `-DOpenCV_DIR` 指定安装位置，Release 使用 `cmake --install` 部署 Qt、OpenCV 及 FFmpeg 插件。本机已生成 `build/package-release`，入口为 `bin/yolo_widgets.exe`。
- **验证**：Debug / Release 构建及无 Qt 冒烟测试通过。修改前后同一 Debug 环境狗图框 `(134,92 202x233)`、类别 `dog` / 16、置信度 `0x1.aead06p-1` 位级一致；单次推理后测试置信度升高到 1.00 时无框、降回默认时恢复；NMS 调到 1.00 后保留额外重叠框。清除开发环境 `PATH` 后验证发布包主窗口启动和退出；使用发布目录 DLL 验证中文模型路径、CSV/PNG 导出、空模型错误、视频解码／暂停／重筛／继续。实体摄像头和未装开发工具的独立机器仍待验证。

## 阶段2收尾记录

- **输入**：单图、图片文件夹、视频文件、摄像头由 `InputType` 区分。图片文件夹只处理当前层，按文件名排序，坏图跳过；状态栏逐张显示 `已处理数/总数` 和文件名，结束时汇总。视频与摄像头保留原有统计。
- **导出**：单图和文件夹任务可在启动前选择仅预览、PNG + CSV 或 PNG + JSON，并选择输出目录。`exporter.*` 在检测循环结束后统一写盘，以独立任务子目录保存标注图和一个结果文件，不覆盖原图。标注图缓存上限 512 MiB，超限时不发布部分结果。结果字段包括原文件名、标注图路径、类别名、类别 ID、置信度和检测框像素坐标。
- **启停**：批量图片、视频和摄像头点击“停止”后，在图片或帧边界暂停；可继续、用相同输入与导出设置重新开始，或结束任务。单图和写盘阶段不提供暂停。暂停仍由原有检测线程负责，退出仍走 stop → wait → deleteLater。
- **验证**：主程序已构建通过；无 Qt 检测回归保留狗图 `dog: 0.84`、类别 ID 16、框 `(134,92 202x233)`。已运行图片输入、CSV/JSON 延后导出、批量暂停/继续/重启的线程集成检查。窗口操作、视频和实体摄像头尚未手动验证。
- **本阶段范围**：未实现完整 `TaskConfig`、独立进度信号或图形进度条，也未扩展到视频和摄像头导出。

---

## 1. 项目概况

- **技术栈**：C++17 + Qt6 Widgets + OpenCV DNN + CMake，单机 GUI 检测工具，无 git 仓库。
- **功能**：加载 YOLOv8 ONNX 模型（`models/yolov8n.onnx`，输出 `1×(4+numClasses)×8400`，当前 COCO80），对 **视频文件 / 摄像头** 做逐帧检测，画框显示标签；单图可通过"打开视频"对话框选 *All Files* 喂入（VideoCapture 单帧读取）。
- **当前进度**：**阶段1 已完成并验证**（类别名称体系 + 耗时统计 + classes.txt 支持，检测结果与改动前位级一致）。阶段2 规划见第 8 节。

## 2. 目录结构与文件职责

```
D:\learning\Qt\yolo_widgets\
├── CMakeLists.txt        # qt_add_executable 列出全部源文件；OpenCV_DIR 硬编码（见第3节）
├── main.cpp              # QApplication + MainWindow 启动，无其他逻辑
├── mainwindow.h/.cpp     # 全部 UI：m_imageLabel(画面)/m_statusLabel(状态栏)/打开视频/摄像头/停止三按钮。
│                         # startThread() 创建 DetectThread；stopThread() stop+wait+deleteLater；
│                         # closeEvent 与析构都调 stopThread；m_modelPath 硬编码在构造函数里
├── detectthread.h/.cpp   # 唯一的 worker（QThread）：VideoCapture 打开（"0"→CAP_DSHOW），
│                         # run() 内 while(m_running && cap.read) 循环：detect→画框→emit frameReady(QImage)；
│                         # 每满 1 秒 emit statsUpdated(FPS/数量/耗时)；classes.txt 自动加载在此发生
├── yolodetector.h/.cpp   # 纯 OpenCV 检测器，**不依赖 Qt**：letterbox→blobFromImage→forward→
│                         # 动态解析 rows=out.size[1], cols=out.size[2]→逐列取最大分数→NMSBoxes→
│                         # 坐标还原（pad/scale）。DetectTiming 四字段计时；loadClassNames
├── classnames.h/.cpp     # coco80ClassNames() 内置 80 类静态表（static_assert==80）；
│                         # loadClassNamesFromFile(path, expectedCount, out, errorMsg) 接口
├── models/yolov8n.onnx   # 模型；输出 1×84×8400（4 box + 80 类），COCO80
├── tests/smoke.cpp       # 无 Qt 回归 harness（cl 手动编译，故意不进 qt_add_executable），见第 9 节
├── build/Desktop_Qt_6_12_1_MSVC2022_64bit_Debug/   # 现有构建目录（NMake Makefiles JOM），CLI 与 Qt Creator 共用
└── .qtcreator/
```

仓库外测试资产（不要移动/删除）：
- `D:\learning\Qt\demo\test.jpg` — 回归狗图（沙发上的狗）
- `D:\learning\Qt\demo\result.jpg` — 历史标注输出图（改算法前生成，标注 `class 16: 0.84`）

## 3. 构建环境（全部为绝对路径，均已实测可用）

| 项 | 值 |
|---|---|
| Qt Creator Kit | Desktop_Qt_6_12_1_MSVC2022_64bit（Qt 6.12.1，x64，generator = NMake Makefiles JOM） |
| 编译器后端 | VS "18" BuildTools v18.13.2（MSVC 14.52.37025）：`D:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools`；vcvars：`...\BuildTools\VC\Auxiliary\Build\vcvars64.bat` |
| CMake | `D:\Qt\Tools\CMake_64\bin\cmake.exe`（不在 PATH） |
| jom | `D:\Qt\Tools\QtCreator\bin\jom\jom.exe`（CMAKE_MAKE_PROGRAM=jom，需在 PATH） |
| OpenCV | 4.11.0 预编译 vc16：库 `D:\Qt\opencv\build\x64\vc16\lib`（Debug=opencv_world4110d.lib，Release=opencv_world4110.lib）；**头文件在 `D:\Qt\opencv\build\include`（vc16 目录下没有 include！）**；DLL 在 `D:\Qt\opencv\build\x64\vc16\bin` |

命令行完整构建（cmd，一次可用）：

```bat
call "D:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" && set "PATH=D:\Qt\Tools\CMake_64\bin;D:\Qt\Tools\QtCreator\bin\jom;%PATH%" && cmake --build "D:\learning\Qt\yolo_widgets\build\Desktop_Qt_6_12_1_MSVC2022_64bit_Debug"
```

注意事项：
- CMakeLists.txt 改动后无需手动 reconfigure，`cmake --build` 会自动重跑（阶段1已实测：新增 classnames.cpp 即此方式编入）。
- 用户平时在 Qt Creator 里构建运行；CLI 构建产物与 Qt Creator 共用同一 build 目录。
- 运行自编译 exe（非 Qt Creator 启动）需 `set PATH=D:\Qt\opencv\build\x64\vc16\bin;%PATH%`。
- `OPENCV_LOG_LEVEL=ERROR` 可关掉 OpenCV ONNX importer 的大量 INFO 日志。
- Debug 构建链 debug 版 OpenCV，单帧 infer ≈400–500ms，**视频在 Debug 下卡顿是构建配置所致，不是回归**。
- `opencv_core_parallel_*_64d.dll => FAILED` 告警可忽略（并行后端插件缺失，非必需）。
- 源码 UTF-8，构建已启用 `/utf-8`，中文注释安全；但 UTF-8 中文输出到 GBK 控制台会乱码（仅显示问题）。

## 4. 架构硬约束（阶段2 也必须遵守）

1. **单 worker 线程模型**：读帧、预处理、推理、后处理、画框全部只发生在 `DetectThread::run()`；主线程只做 UI 与 `setPixmap`。不得引入第二个工作线程或把检测挪到主线程。
2. **跨线程 QImage 必须深拷贝**：`matToQImage()` 末尾 `img.copy()` 不能删（cv::Mat 离开作用域后 QImage 会悬空）。
3. **YoloDetector 不依赖 Qt**：只用 OpenCV + std。这样它才能被 tests/smoke.cpp 单独链接。
4. **停止协议**：`std::atomic<bool> m_running` + `stop()` + `wait()`；`MainWindow::stopThread()` 模式（stop→wait→deleteLater→置空）在析构和 closeEvent 都必须走，否则退出崩溃。
5. **动态类别数**：`numClasses = rows - 4`，`rows = out.size[1]`、`cols = out.size[2]`，禁止写死 84/8400/80。
6. **检测数值路径冻结**：letterbox、blobFromImage（1/255、BGR2RGB）、逐列 argmax、`NMSBoxes`、坐标还原（pad_x/pad_y/scale + 裁剪到图像边界）的数学逻辑一个字符都不能变——改动前必须跑第 9 节基线并保持 `dog: 0.84` 输出不变。
7. 信号 `frameReady(QImage)` / `statsUpdated(QString)` / `errorOccurred(QString)` 的签名与语义不得破坏（阶段2 可新增信号）。

## 5. 阶段1已完成内容（本次交接的基线代码）

- **classnames**：内置 COCO80（`coco80ClassNames()`）；`loadClassNamesFromFile()` 支持 CRLF/空行过滤；`expectedCount>0` 时数量校验，不符返回 false + 明确错误串（文件打不开/空文件/数量不符三种错误均有中文错误信息）。
- **YoloDetector**：
  - `Detection` 新增 `std::string className`（无可用名称时为空）；
  - 新增 `DetectTiming{preprocessMs, inferMs, postprocessMs, totalMs}`，`detect(src, DetectTiming* timing = nullptr)` 分段计时（`steady_clock`），提前返回路径也能正确填值；
  - `load()` 成功后默认用内置 COCO80；`loadClassNames(path, &err)` 覆盖，失败保留原名称、检测不受影响；
  - 类别数不匹配：detect 时用 `rows-4` 校验名称数，不符则 **std::cerr 告警一次**（`m_classNameMismatchWarned`），之后回退 classId，不崩溃。
- **DetectThread**：
  - 标签：`d.className.empty() ? cv::format("class %d: %.2f", ...) : cv::format("%s: %.2f", ...)`；
  - 状态栏每秒：`FPS: %1 | Detections: %2 | pre %3ms infer %4ms post %5ms`（该秒内逐帧平均）；
  - 自动尝试加载模型同目录 `classes.txt`（`std::filesystem` 从 m_modelPath 推导），不存在→内置表；存在但加载失败→qWarning，继续跑。
- **CMakeLists.txt** 已加入 classnames.h/.cpp。
- **tests/smoke.cpp** 回归 harness（Qt-free，5 项测试）。

## 6. 已验证回归基线（改动前后的对照锚点）

- 狗图 `D:\learning\Qt\demo\test.jpg` → **`dog: 0.84`（id=16），box=(134,92 202x233)**；与历史 `result.jpg` 上 `class 16: 0.84` 位级一致（数值路径未动）。
  ⚠️ 用户曾记忆为 "0.94"——那是近似值，真实基准就是 0.84，勿再"修"分数。
- smoke 测试 5 项全部通过（内置表正确 / 文件缺失报错 / 5 行不匹配→告警一次→回退 / 80 行生效 / 计时稳定输出）。
- jom 全量构建 0 error 0 warning（可链接警告除外）。

## 7. 已知陷阱与错误处理约定

- **模型路径**：`mainwindow.cpp` 构造函数里 `m_modelPath` 硬编码，换模型只改这一行；MainWindow 启动线程前会检查文件存在。
- **相对路径陷阱**：GUI 进程的工作目录不可控。DetectThread 用模型目录推导 classes.txt 路径就是为这个；新代码涉及文件路径一律从已知绝对路径推导或让用户选择，不要裸用相对路径。tests/smoke.cpp 里测试生成的 classes.txt 用相对路径是特例（harness 的 CWD 可控）。
- **文件读写竞态**：同一作用域内 ofstream 未析构就读该文件会读到空内容（Windows 缓冲未刷盘）——smoke.cpp 测试3/4 用嵌套作用域先关闭再读，这个坑已经踩过一次。
- **QThread 析构**：`~DetectThread()` 已做 stop+wait；任何新线程类必须复制此模式，且 MainWindow 的 stopThread 必须在 closeEvent 与析构都调用。
- **类别数不匹配只告警一次**：`m_classNameMismatchWarned` 在 `load()`/`loadClassNames()` 成功时重置；不要改成每帧告警。
- **toLocal8Bit 编码**：`m_modelPath/m_source` 用 `toLocal8Bit().toStdString()`，非 ASCII 路径有风险（现状可接受，改动需谨慎）。
- **单图喂入的 Stopped 行为**：VideoCapture 读单帧图后下一帧失败，循环退出并 emit `Stopped` 覆盖状态栏——这是原有行为，不是 bug。
- **异常策略**：模型加载失败 `readNetFromONNX` 的 cv::Exception 在 `load()` 内 catch 并返回 false；Detector API 不向外抛异常，统一 bool + errorMsg 出参。

## 8. 阶段2目标与边界

**目标**（方向已由用户确定，细节开工前先与用户确认）：
- `TaskConfig`：模型路径、inputSize、confThreshold、nmsThreshold、classes.txt 路径等集中成结构体，替代散落的参数与硬编码；
- `InputType` 四类输入：**单张图片 / 图片目录(批量) / 视频文件 / 摄像头**；
- 进度信号：批量/视频处理向 UI 报告进度（新增信号，不动现有三个信号）；
- `Exporter`：检测结果导出 **CSV / JSON**（每帧检测框：类名/类id/置信度/框坐标/帧号或文件名）；
- 线程模型与检测算法约束不变（第 4 节全部适用）。

**非目标（明确不做）**：GPU/多后端加速、多模型并行、网络流、UI 大重构（Model/View）、参数热更新、新增第三方依赖、国际化。

**建议实现顺序**：TaskConfig → InputType 分发（图片/目录走 imread，视频/摄像头走现有 VideoCapture 路径）→ 进度信号 → Exporter（先 CSV 后 JSON）。

## 9. 验证方式与命令

**(a) 编译主程序**：第 3 节命令行构建，0 error 即通过。

**(b) 跑 smoke 回归**（在仓库根目录执行，本命令已实测可用；`/Fo:build\` 使 .obj 不污染仓库根目录）：

```bat
call "D:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" && cd /d D:\learning\Qt\yolo_widgets && cl /nologo /std:c++17 /utf-8 /EHsc /MDd /Fe:build\smoke.exe /Fo:build\ tests\smoke.cpp yolodetector.cpp classnames.cpp /I . /I D:\Qt\opencv\build\include /link /LIBPATH:"D:\Qt\opencv\build\x64\vc16\lib" opencv_world4110d.lib && set "PATH=D:\Qt\opencv\build\x64\vc16\bin;%PATH%" && set "OPENCV_LOG_LEVEL=ERROR" && build\smoke.exe
```

运行会在 CWD 生成 `_mismatch_classes.txt` / `_ok_classes.txt` 两个临时测试文件（测试3/4 的输入），跑完可删；`build\smoke.exe` 及 obj 同为一次性产物。

期望关键输出（回归判定）：

```
[builtin] coco80 size=80, names[16]=dog, names[79]=toothbrush
[detect] dog: 0.84 (id=16) box=(134,92 202x233)
[timing] pre=...ms infer=...ms post=...ms total=...ms
[expect 0] missing file -> ok=0 err=...
[expect 1] mismatch-count load -> ok=1 size=5
[YoloDetector] warning: loaded 5 class names but model outputs 80 classes, falling back to classId labels
[fallback] className='' id=16 score=0.84
[expect 1] 80-line load -> ok=1 size=80
[file-detect] dog: 0.84
DONE
```

`(134,92 202x233)` 必须逐位一致；分数因浮点环境波动 0.01 内可接受，`dog` 与 id=16 必须一致。

**(c) UI 手动回归**：Qt Creator 运行 → 打开视频（文件类型选 *All Files*）选 `D:\learning\Qt\demo\test.jpg` → 显示 `dog: 0.84`，随后状态栏 `Stopped`（单帧图原有行为）→ 再用视频文件与摄像头各测一次，确认标签为类名、FPS 行带 pre/infer/post 耗时、停止按钮与关闭窗口均正常退出。

## 10. 下一步第一步建议

1. **先读代码再动手**：按 `yolodetector.h/.cpp → detectthread.cpp → mainwindow.cpp → classnames.cpp → tests/smoke.cpp` 顺序通读（合计约 700 行），对照本文件第 4 节理解约束。**不要直接重写**。
2. 动手前先跑一遍第 9 节基线（构建 + smoke + 狗图），把当前输出留作对照。
3. 阶段2 开工前先向用户确认 TaskConfig 字段清单、四类输入的 UI 交互方式（按钮布局）、CSV/JSON 的字段格式，再给实现计划（先计划后编码，多文件改动走 plan 模式）。
4. 改动一律保持第 4 节硬约束；任何触碰数值路径的念头都需要基线输出位级一致来背书。
