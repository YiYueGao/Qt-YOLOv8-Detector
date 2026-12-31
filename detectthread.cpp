#include "detectthread.h"
#include "yolodetector.h"

#include <opencv2/opencv.hpp>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QThread>
#include <algorithm>
#include <cmath>
#include <exception>
#include <limits>
#include <utility>

// 仅为开启保存的任务缓存标注图，避免大批量图片无限占用内存。
static constexpr qsizetype kImageExportByteLimit = 512 * 1024 * 1024;

static QImage matToQImage(const cv::Mat& bgr) {
    cv::Mat rgb;
    cv::cvtColor(bgr, rgb, cv::COLOR_BGR2RGB);
    QImage img(rgb.data, rgb.cols, rgb.rows, (int)rgb.step, QImage::Format_RGB888);
    return img.copy();  // 必须深拷贝，rgb 离开作用域后 QImage 才不会悬空
}

static bool readImage(const QString& path, cv::Mat& frame, QString& errorMsg)
{
    // 用 QFile 打开原始路径，避免中文路径经 OpenCV 窄字符接口时丢失。
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        errorMsg = QStringLiteral("无法打开图片: %1").arg(path);
        return false;
    }
    if (file.size() > std::numeric_limits<int>::max()) {
        errorMsg = QStringLiteral("图片文件过大: %1").arg(path);
        return false;
    }
    QByteArray bytes = file.readAll();
    if (file.error() != QFileDevice::NoError) {
        errorMsg = QStringLiteral("无法读取图片: %1").arg(path);
        return false;
    }
    if (bytes.isEmpty()) {
        errorMsg = QStringLiteral("图片文件为空: %1").arg(path);
        return false;
    }
    if (bytes.size() > std::numeric_limits<int>::max()) {
        errorMsg = QStringLiteral("图片文件过大: %1").arg(path);
        return false;
    }
    try {
        const cv::Mat encoded(1, static_cast<int>(bytes.size()), CV_8UC1, bytes.data());
        frame = cv::imdecode(encoded, cv::IMREAD_COLOR);
        if (!frame.empty()) return true;
    } catch (const cv::Exception& e) {
        qWarning("图片解码异常: %s", e.what());
    }
    errorMsg = QStringLiteral("无法解码图片: %1").arg(path);
    return false;
}

DetectThread::DetectThread(const QString& modelPath,
                           InputType inputType,
                           const QString& source,
                           QObject* parent,
                           const ExportOptions& exportOptions,
                           int confidencePercent,
                           int nmsPercent)
    : QThread(parent),
    m_confidencePercent(std::clamp(confidencePercent, 0, 100)),
    m_nmsPercent(std::clamp(nmsPercent, 0, 100)),
    m_modelPath(modelPath),
    m_inputType(inputType),
    m_source(source),
    m_exportOptions(exportOptions) {}

DetectThread::~DetectThread() {
    stop();
    wait();
}

void DetectThread::stop() {
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_running = false;
    }
    m_pauseChanged.notify_all();
}

bool DetectThread::requestPause()
{
    std::lock_guard<std::mutex> lock(m_pauseMutex);
    if (!m_running || !m_acceptPause || m_inputType == InputType::Image) return false;
    m_pauseRequested = true;
    return true;
}

void DetectThread::resume()
{
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_pauseRequested = false;
        ++m_resumeCount;
    }
    m_pauseChanged.notify_all();
}

void DetectThread::setThresholds(int confidencePercent, int nmsPercent)
{
    // 发布一组一致的阈值，并唤醒暂停或已完成的预览。
    {
        std::lock_guard<std::mutex> lock(m_pauseMutex);
        m_confidencePercent = std::clamp(confidencePercent, 0, 100);
        m_nmsPercent = std::clamp(nmsPercent, 0, 100);
        ++m_thresholdRevision;
    }
    m_pauseChanged.notify_all();
}

void DetectThread::run()
try {
    cv::VideoCapture cap;
    QStringList imagePaths;
    const bool isBatch = m_inputType == InputType::ImageDirectory;
    const bool isImageInput = isBatch || m_inputType == InputType::Image;

    switch (m_inputType) {
    case InputType::Image:
        imagePaths.append(m_source);
        break;
    case InputType::ImageDirectory: {
        const QDir directory(m_source);
        if (!directory.exists() || !directory.isReadable()) {
            emit errorOccurred(QStringLiteral("无法打开图片文件夹: %1").arg(m_source));
            return;
        }
        const QStringList imageFilters{
            QStringLiteral("*.jpg"), QStringLiteral("*.jpeg"), QStringLiteral("*.png"),
            QStringLiteral("*.bmp"), QStringLiteral("*.webp"), QStringLiteral("*.tif"),
            QStringLiteral("*.tiff")
        };
        // 仅枚举当前目录，固定按文件名排序。
        const QStringList names = directory.entryList(imageFilters, QDir::Files, QDir::Name);
        for (const QString& name : names) {
            if (!m_running) return;
            imagePaths.append(directory.absoluteFilePath(name));
        }
        if (imagePaths.isEmpty()) {
            emit errorOccurred(QStringLiteral("文件夹内没有支持的图片: %1").arg(m_source));
            return;
        }
        break;
    }
    case InputType::Video:
        cap.open(m_source.toLocal8Bit().toStdString());
        break;
    case InputType::Camera:
        // Windows 下用 DSHOW 打开摄像头更稳
        cap.open(0, cv::CAP_DSHOW);
        break;
    }

    if (!isImageInput && !cap.isOpened()) {
        emit errorOccurred(m_inputType == InputType::Camera
                               ? QStringLiteral("无法打开默认摄像头。请检查连接、系统摄像头权限，或关闭其他占用摄像头的程序。")
                               : QStringLiteral("无法打开视频：%1\n请检查文件是否存在、可读取且编码受支持。 ").arg(m_source));
        return;
    }
    if (!m_running) return;

    YoloDetector detector;
    {
        // Qt 负责读路径，模型字节只在加载阶段保留。
        QFile modelFile(m_modelPath);
        if (!modelFile.open(QIODevice::ReadOnly)) {
            emit errorOccurred(QStringLiteral("无法打开模型：%1\n请确认文件存在且有读取权限。")
                                   .arg(m_modelPath));
            return;
        }
        const QByteArray modelBytes = modelFile.readAll();
        if (modelFile.error() != QFileDevice::NoError) {
            emit errorOccurred(QStringLiteral("无法读取模型：%1\n请选择可读取的 ONNX 文件。")
                                   .arg(m_modelPath));
            return;
        }
        std::string errorMsg;
        if (!m_running) return;
        if (!detector.loadFromBuffer(modelBytes.constData(), modelBytes.size(), errorMsg)) {
            emit errorOccurred(QStringLiteral("加载模型失败：%1\n%2")
                                   .arg(m_modelPath, QString::fromStdString(errorMsg)));
            return;
        }
    }

    // 模型同目录有 classes.txt 时优先加载（覆盖内置 COCO80）；
    // 加载失败只告警，不影响检测流程
    const QString classesPath = QFileInfo(m_modelPath).dir().filePath(QStringLiteral("classes.txt"));
    if (QFileInfo::exists(classesPath)) {
        std::string err;
        if (!detector.loadClassNames(classesPath.toLocal8Bit().toStdString(), &err)) {
            qWarning("classes.txt 加载失败: %s", err.c_str());
        }
    }

    cv::Mat lastFrame;  // 未画框的最新一帧，只由当前线程访问。
    DetectTiming timing;
    unsigned int renderedRevision = 0;
    bool previewFailed = false;
    const auto render = [&](std::vector<Detection>& detections, QImage& annotated) {
        float confidence;
        float nms;
        {
            std::lock_guard<std::mutex> lock(m_pauseMutex);
            confidence = static_cast<float>(m_confidencePercent) / 100.0f;
            nms = static_cast<float>(m_nmsPercent) / 100.0f;
            renderedRevision = m_thresholdRevision;
        }
        std::string errorMsg;
        if (!detector.filter(confidence, nms, detections, timing, errorMsg)) {
            if (m_running) emit errorOccurred(QStringLiteral("%1\n模型：%2")
                .arg(QString::fromStdString(errorMsg), m_modelPath));
            return false;
        }
        // 画在副本上，重筛时不会残留旧框。
        cv::Mat frame = lastFrame.clone();
        for (const auto& d : detections) {
            cv::rectangle(frame, d.box, cv::Scalar(0, 255, 0), 2);
            const cv::String label = d.className.empty()
                ? cv::format("class %d: %.2f", d.classId, d.score)
                : cv::format("%s: %.2f", d.className.c_str(), d.score);
            cv::putText(frame, label, cv::Point(d.box.x, std::max(0, d.box.y - 5)),
                        cv::FONT_HERSHEY_SIMPLEX, 0.6, cv::Scalar(0, 255, 0), 2);
        }
        annotated = matToQImage(frame);
        if (m_running) {
            emit frameReady(annotated);
            emit previewCountChanged(static_cast<int>(detections.size()));
        }
        return true;
    };

    const auto waitForInput = [&](bool previewOnly, bool finishing) {
        std::unique_lock<std::mutex> lock(m_pauseMutex);
        bool paused = false;
        bool notified = false;
        auto resumeCount = m_resumeCount;
        while (m_running && (previewOnly || m_pauseRequested)) {
            if (!previewOnly && (!notified || resumeCount != m_resumeCount)) {
                paused = notified = true;
                resumeCount = m_resumeCount;
                lock.unlock();
                emit pausedAtBoundary();
                lock.lock();
            } else if (!lastFrame.empty() && renderedRevision != m_thresholdRevision) {
                // 重筛和画框不持锁，滑块可以继续提交最新值。
                lock.unlock();
                std::vector<Detection> detections;
                QImage annotated;
                if (!render(detections, annotated)) {
                    previewFailed = true;
                    return paused;
                }
                lock.lock();
            } else {
                m_pauseChanged.wait(lock);
            }
        }
        if (finishing) m_acceptPause = false;
        return paused;
    };

    qsizetype imageIndex = 0;
    qsizetype skipped = 0;
    QString firstImageError;
    const bool exportRequested = isImageInput && !m_exportOptions.directory.isEmpty();
    bool exportLimitExceeded = false;
    qsizetype bufferedBytes = 0;
    std::vector<ImageExportResult> exportResults;
    double lastTick = (double)cv::getTickCount();
    int frameCount = 0;
    double preSum = 0.0;
    double inferSum = 0.0;
    double postSum = 0.0;

    // 视频总帧数只读取一次元数据，不预解码；无效或不可靠时按 0 处理（界面显示忙碌）。
    int videoFrameTotal = 0;
    if (m_inputType == InputType::Video) {
        const double totalFrames = cap.get(cv::CAP_PROP_FRAME_COUNT);
        if (std::isfinite(totalFrames) && totalFrames > 0.0
            && totalFrames <= static_cast<double>(std::numeric_limits<int>::max())) {
            videoFrameTotal = static_cast<int>(totalFrames);
        }
    }
    // 已通过全部前置校验并进入任务循环：批量图片、视频、摄像头报告初始进度；单图不报告。
    if (m_running) {
        if (isBatch) {
            emit progressUpdated(0, static_cast<int>(imagePaths.size()));
        } else if (m_inputType == InputType::Video) {
            emit progressUpdated(0, videoFrameTotal);
        } else if (m_inputType == InputType::Camera) {
            emit progressUpdated(0, 0);
        }
    }
    // 视频按实际完成处理的帧数推进进度，独立于每秒统计窗口。
    int processedFrames = 0;

    while (m_running) {
        if (waitForInput(false, false)) {
            // 暂停时间不计入视频和摄像头的帧率统计窗口。
            lastTick = (double)cv::getTickCount();
            frameCount = 0;
            preSum = inferSum = postSum = 0.0;
        }
        if (!m_running || previewFailed) return;
        bool refreshPreview;
        {
            std::lock_guard<std::mutex> lock(m_pauseMutex);
            refreshPreview = !lastFrame.empty() && renderedRevision != m_thresholdRevision;
        }
        if (refreshPreview) {
            // 在开始下一次读帧与推理前，先应用上一帧之后提交的阈值。
            std::vector<Detection> detections;
            QImage annotated;
            if (!render(detections, annotated)) return;
        }
        if (!m_running) return;
        cv::Mat frame;
        QString imageName;
        if (isImageInput) {
            if (imageIndex >= imagePaths.size()) break;
            const QString& path = imagePaths.at(imageIndex++);
            imageName = QFileInfo(path).fileName();
            QString errorMsg;
            if (!readImage(path, frame, errorMsg)) {
                if (!isBatch) {
                    emit errorOccurred(errorMsg);
                    return;
                }
                if (firstImageError.isEmpty()) firstImageError = errorMsg;
                ++skipped;
                emit statsUpdated(QStringLiteral("批量处理 %1/%2：跳过 %3")
                                      .arg(imageIndex).arg(imagePaths.size()).arg(imageName));
                // 坏图也推进进度，避免批量进度卡住。
                emit progressUpdated(static_cast<int>(imageIndex), static_cast<int>(imagePaths.size()));
                continue;
            }
        } else if (!cap.read(frame) || frame.empty()) {
            // 视频读完通常是正常结束；首帧失败和摄像头中断需要明确提示。
            if (m_running && (lastFrame.empty() || m_inputType == InputType::Camera)) {
                emit errorOccurred(m_inputType == InputType::Camera
                    ? QStringLiteral("无法读取摄像头画面。请检查设备连接和摄像头权限后重试。")
                    : QStringLiteral("无法解码视频首帧：%1\n请检查文件内容，或换用其他视频。 ").arg(m_source));
                return;
            }
            break;
        }
        if (!m_running) break;

        std::string errorMsg;
        if (!detector.infer(frame, timing, errorMsg)) {
            if (m_running) emit errorOccurred(QStringLiteral("%1\n模型：%2")
                .arg(QString::fromStdString(errorMsg), m_modelPath));
            return;
        }
        lastFrame = std::move(frame);
        if (!m_running) break;

        // 推理完成后读取最新滑块值，正在推理的帧不必等待下一帧才应用阈值。
        std::vector<Detection> detections;
        QImage annotated;
        if (!render(detections, annotated)) return;
        preSum += timing.preprocessMs;
        inferSum += timing.inferMs;
        postSum += timing.postprocessMs;

        if (isImageInput) {
            if (isBatch) {
                emit statsUpdated(QStringLiteral("批量处理 %1/%2：%3 | 检测框：%4")
                                      .arg(imageIndex).arg(imagePaths.size()).arg(imageName)
                                      .arg(detections.size()));
            } else {
                emit statsUpdated(QStringLiteral("图片处理完成：%1 | 检测框：%2 | 耗时：%3 ms")
                                      .arg(imageName).arg(detections.size())
                                      .arg(timing.totalMs, 0, 'f', 1));
            }
            // 每张成功渲染后追加该帧指标；fps 为 -1 表示图片类输入无 FPS 语义。
            // 在检测结果被移动到导出缓存前读取检测数，且此处不持有互斥锁。
            emit metricsUpdated(-1.0, static_cast<int>(detections.size()),
                                timing.preprocessMs, timing.inferMs, timing.postprocessMs);
            if (exportRequested && !exportLimitExceeded) {
                const qsizetype imageBytes = annotated.sizeInBytes();
                if (imageBytes > kImageExportByteLimit - bufferedBytes) {
                    // 继续预览，但不发布缺少部分图片的导出结果。
                    exportLimitExceeded = true;
                    exportResults.clear();
                } else {
                    bufferedBytes += imageBytes;
                    exportResults.push_back({imageName, std::move(annotated), std::move(detections)});
                }
            }
            // 批量图片每成功处理一张推进一次进度；单图不报告进度。
            if (isBatch) {
                emit progressUpdated(static_cast<int>(imageIndex), static_cast<int>(imagePaths.size()));
            }
            continue;
        }

        ++frameCount;
        const double nowTick = (double)cv::getTickCount();
        const double elapsed = (nowTick - lastTick) / cv::getTickFrequency();

        if (elapsed >= 1.0) {
            const double fps = frameCount / elapsed;
            emit statsUpdated(QStringLiteral(
                                  "FPS: %1 | Detections: %2 | pre %3ms infer %4ms post %5ms")
                                  .arg(fps, 0, 'f', 1)
                                  .arg(detections.size())
                                  .arg(preSum / frameCount, 0, 'f', 1)
                                  .arg(inferSum / frameCount, 0, 'f', 1)
                                  .arg(postSum / frameCount, 0, 'f', 1));
            // 同一统计窗口追加只读指标；fps、检测数与文本一致，耗时为该窗口逐帧平均。
            emit metricsUpdated(fps, static_cast<int>(detections.size()),
                                preSum / frameCount, inferSum / frameCount, postSum / frameCount);
            frameCount = 0;
            preSum = 0.0;
            inferSum = 0.0;
            postSum = 0.0;
            lastTick = nowTick;
        }

        // 视频每完成一帧处理推进进度，总数未知时保持 0/0 忙碌；摄像头无可确定总数，重复 0/0。
        if (m_inputType == InputType::Video) {
            ++processedFrames;
            emit progressUpdated(videoFrameTotal > 0 ? processedFrames : 0, videoFrameTotal);
        } else if (m_inputType == InputType::Camera) {
            emit progressUpdated(0, 0);
        }

        QThread::msleep(1);
    }

    waitForInput(false, true);
    if (!m_running || previewFailed) return;
    // 结束读取时释放设备，后续只保留最后一帧供滑块预览。
    if (!isImageInput) {
        cap.release();
        emit statsUpdated(QStringLiteral("Stopped"));
    }
    if (isBatch && skipped == imagePaths.size()) {
        emit errorOccurred(QStringLiteral("文件夹中的 %1 张图片均无法读取。\n%2")
                               .arg(skipped).arg(firstImageError));
        return;
    }

    QString summary;
    if (isBatch) {
        summary = QStringLiteral("批量处理完成：成功 %1 张，跳过 %2 张")
                      .arg(imagePaths.size() - skipped).arg(skipped);
    } else if (exportRequested) {
        summary = QStringLiteral("图片处理完成");
    }
    bool saved = true;
    if (exportRequested) {
        if (exportLimitExceeded) {
            emit errorOccurred(QStringLiteral("%1。标注图片缓存超过 512 MiB，本次未保存，请分批处理。").arg(summary));
            saved = false;
        } else {
            emit statsUpdated(QStringLiteral("%1，正在保存结果…").arg(summary));
            QString savedDirectory;
            QString errorMsg;
            saved = Exporter::save(m_exportOptions, exportResults, m_running, savedDirectory, errorMsg);
            if (!m_running) return;
            if (saved) {
                summary += QStringLiteral(" | 已保存至：%1").arg(savedDirectory);
            } else {
                emit errorOccurred(QStringLiteral("%1。保存失败：%2\n输出目录：%3\n请检查权限或更换目录后重试。")
                                       .arg(summary, errorMsg, m_exportOptions.directory));
            }
        }
    }
    // 批量缓存不能随预览驻留；已保存的文件也不会被滑块重写。
    exportResults.clear();
    if (saved && !summary.isEmpty()) emit statsUpdated(summary);
    if (m_running && !lastFrame.empty()) {
        emit previewAvailable();
        waitForInput(true, false);
    }
} catch (const cv::Exception& e) {
    qWarning("检测任务失败: %s", e.what());
    if (m_running) emit errorOccurred(QStringLiteral("无法处理输入：%1\n请检查设备或输入文件后重试。")
        .arg(m_source.isEmpty() ? QStringLiteral("默认摄像头") : m_source));
} catch (const std::exception& e) {
    // 进程内常规异常在任务边界结束，主窗口仍可重新启动任务。
    qWarning("检测任务失败: %s", e.what());
    if (m_running) emit errorOccurred(QStringLiteral("任务意外中止。请检查系统内存、输入文件和输出目录后重试。"));
}
