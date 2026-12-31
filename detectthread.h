#ifndef DETECTTHREAD_H
#define DETECTTHREAD_H

#endif // DETECTTHREAD_H


#pragma once

#include "exporter.h"

#include <QThread>
#include <QImage>
#include <QString>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <string>

enum class InputType {
    Image,
    ImageDirectory,
    Video,
    Camera
};

class DetectThread : public QThread {
    Q_OBJECT

public:
    DetectThread(const QString& modelPath,
                 InputType inputType,
                 const QString& source,
                 QObject* parent = nullptr,
                 const ExportOptions& exportOptions = {},
                 int confidencePercent = 25,
                 int nmsPercent = 45);
    ~DetectThread() override;

    void stop();
    bool requestPause();
    void resume();
    // 主界面只提交阈值，不访问检测器或画面缓存。
    void setThresholds(int confidencePercent, int nmsPercent);

signals:
    void pausedAtBoundary();
    void previewAvailable();
    void previewCountChanged(int count);
    void frameReady(QImage image);
    void statsUpdated(QString text);
    void errorOccurred(QString message);
    // 只读遥测：进度 total <= 0 表示总数未知（界面显示忙碌动画）；
    // 指标 fps < 0 表示图片类输入，没有 FPS 语义。
    void progressUpdated(int current, int total);
    void metricsUpdated(double fps, int detections, double preMs, double inferMs, double postMs);

protected:
    void run() override;

private:
    // 阈值与暂停共用互斥量和唤醒条件，快速拖动只保留最新一组值。
    std::mutex m_pauseMutex;
    std::condition_variable m_pauseChanged;
    bool m_pauseRequested = false;
    bool m_acceptPause = true;
    unsigned int m_resumeCount = 0;
    int m_confidencePercent;
    int m_nmsPercent;
    unsigned int m_thresholdRevision = 0;
    QString m_modelPath;
    InputType m_inputType;
    QString m_source;
    ExportOptions m_exportOptions;
    std::atomic<bool> m_running{true};
};