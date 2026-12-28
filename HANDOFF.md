# HANDOFF — yolo_widgets 交接文档

> 更新日期：2026-12-28（阶段3收尾）。长期硬约束与代码风格见 `AGENTS.md`。
> 最新状态见阶段3；下方阶段1/2记录保留作历史与回归参考。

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
