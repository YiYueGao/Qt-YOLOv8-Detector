# AGENTS.md — 长期硬约束与代码风格

> 本文件只放跨会话不变的规则。阶段性状态、构建命令、验证基线见 `HANDOFF.md`。

## 语言与工具链

- C++17 / Qt6 Widgets / OpenCV DNN / CMake。不引入新的第三方依赖，除非用户明确要求。
- 源码一律 UTF-8，构建启用 `/utf-8`，中文注释是本仓库惯例，保持。
- `yolodetector.*` 与 `classnames.*` **禁止 include 任何 Qt 头**（它们必须能被无 Qt 的测试程序单独链接）。

## 架构硬约束（违反即为 bug，不视为可重构项）

1. 读帧、预处理、推理、后处理、画框只允许出现在 `DetectThread::run()`；主线程只做 UI 与 `setPixmap`。不得增加工作线程。
2. 跨线程传递 `QImage` 前必须深拷贝（`matToQImage()` 的 `img.copy()` 不可删）。
3. 停止协议固定为 `std::atomic<bool> m_running` + `stop()` + `wait()`；线程宿主（MainWindow）在析构与 closeEvent 中都必须走完整的 stop→wait→deleteLater 流程。
4. 模型输出解析必须动态：`rows = out.size[1]`、`cols = out.size[2]`、`numClasses = rows - 4`。禁止写死 84 / 8400 / 80。
5. **检测数值路径冻结**：letterbox 参数（灰底 114,114,114、INTER_LINEAR、居中 padding）、blob（1/255、swapRB=true）、逐列取最大类别分、`NMSBoxes(conf, nms)`、坐标还原（减 pad、除 scale、裁剪到图像边界）不得改动语义或顺序。触碰这些代码时必须以回归输出位级一致为验收标准。
6. `frameReady(QImage)` / `statsUpdated(QString)` / `errorOccurred(QString)` 三个信号签名不可改，语义不可降级；扩展功能用新信号。

## 错误处理约定

- Detector / 工具层 API 统一 `bool 返回 + errorMsg 出参`，不向外抛异常；`cv::Exception` 在边界处 catch。
- 非致命问题（如 classes.txt 类别数不匹配）降级处理：**告警一次**并回退（className 置空→显示端回退 classId），绝不崩溃、不中断检测主循环。
- 文件不存在 / 打不开 / 内容为空 / 数量不符必须返回可读的中文错误信息。
- 用户可见错误走 `errorOccurred` 信号（QMessageBox），内部诊断走 qWarning / std::cerr。

## 代码风格（与现有文件保持一致）

- 命名：类型 PascalCase；函数/变量 camelCase；成员 `m_` 前缀；常量 `k` 前缀（如 kCoco80Count）；Qt UI 字符串用 `QStringLiteral`；文件内私有辅助用匿名 namespace 或 `static` 自由函数。
- 缩进 4 空格，不用 tab；函数大括号换行起，控制流大括号同行起（照抄现有文件即可）。
- 头文件：新文件用 include guard + `#pragma once`；旧文件的怪异双 guard 不必"修"，除非正好重写该文件。
- 注释密度与现有文件一致：关键分支、非显然的设计决定、陷阱处写中文注释；不复述代码。
- 不做与任务无关的顺手重构/重排 include/改格式。
- 写的每一段代码都必须要有注释，关键的要详细一些，一般的可以简介一点。

## 任务执行协议

- 每次开始新窗口时候，必须先读取项目根目录的 HANDOFF.md，了解当前项目状态、构建方式及验证基线。
- 修改代码前，必须读取相关源文件，不得仅凭历史对话推测当前实现。
- 开发者问问题的时候，优先回答用户的问题，然后让用户判断是否需要修改代码，不要直接自己就修改代码
- 任务完成后，若项目状态、构建方式或验证基线发生变化，必须同步更新 HANDOFF.md。

## 禁止事项

- 禁止把检测逻辑搬进 UI 层，或把 UI 更新塞进 worker 循环（跨线程直接改控件是错的，一律走信号）。
- 禁止在 detect 主循环里做任何阻塞式 IO（弹窗、写大文件）——导出/写盘类需求放批后处理或单独阶段。
- 禁止"顺手升级"到 C++20/23 或更换 OpenCV 版本。
- 非用户要求不初始化 git、不提交。
