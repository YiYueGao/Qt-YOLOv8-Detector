#ifndef EXPORTER_H
#define EXPORTER_H

#pragma once

#include "yolodetector.h"

#include <QImage>
#include <QString>
#include <atomic>
#include <vector>

enum class ExportFormat {
    Csv,
    Json
};

struct ExportOptions {
    QString directory;  // 为空时仅预览
    ExportFormat format = ExportFormat::Csv;
};

struct ImageExportResult {
    QString fileName;
    QImage annotatedImage;
    std::vector<Detection> detections;
};

class Exporter {
public:
    // 仅在检测循环结束后调用。成功时返回本次任务的结果目录。
    static bool save(const ExportOptions& options,
                     const std::vector<ImageExportResult>& results,
                     const std::atomic<bool>& running,
                     QString& savedDirectory,
                     QString& errorMsg);
};

#endif // EXPORTER_H
