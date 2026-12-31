#pragma once

#include "exporter.h"

#include <QMainWindow>
#include <QImage>
#include <QString>

class QComboBox;
class QLabel;
class QLineEdit;
class QSlider;
class QPushButton;
class QProgressBar;
class QWidget;
class QCloseEvent;
class DetectThread;
class ImageViewer;
enum class InputType;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;

private slots:
    void chooseModel();
    void chooseOutputDirectory();
    void updateThresholds();
    void openImage();
    void openImageDirectory();
    void openVideo();
    void openCamera();
    void stopDetection();
    void resumeDetection();
    void restartDetection();
    void onFrame(QImage image);
    void onStats(QString text);
    void onError(QString message);
    void onProgress(int current, int total);
    void onMetrics(double fps, int detections, double preMs, double inferMs, double postMs);

private:
    // 头部状态胶囊只表达任务阶段；底部 m_statusLabel 继续显示线程给出的详细文字。
    enum class RunState {
        Ready,
        Running,
        Paused,
        Stopped,
        Error
    };

    void startThread(InputType inputType, const QString& source);
    void launchTask(InputType inputType, const QString& source, const ExportOptions& exportOptions,
                    const QString& modelPath);
    void resetTaskControls(bool running);
    void stopThread();
    void refreshModelInfo();
    void setRunState(RunState state);
    void setStatusDetail(const QString& text);
    void resetMetricValues();

    // 路径设置用于新任务，运行中的任务保留启动时的路径。
    QLineEdit* m_modelDisplay = nullptr;
    QLineEdit* m_outputDisplay = nullptr;
    QSlider* m_confidenceSlider = nullptr;
    QSlider* m_nmsSlider = nullptr;
    QLabel* m_confidenceValue = nullptr;
    QLabel* m_nmsValue = nullptr;
    QLabel* m_previewCount = nullptr;
    QComboBox* m_imageExport = nullptr;
    ImageViewer* m_imageViewer = nullptr;
    QLabel* m_statusLabel = nullptr;
    QLabel* m_statusPill = nullptr;
    QLabel* m_modelNameLabel = nullptr;
    QLabel* m_classHint = nullptr;
    QWidget* m_progressPanel = nullptr;
    QLabel* m_progressCount = nullptr;
    QProgressBar* m_progressBar = nullptr;
    QLabel* m_fpsValue = nullptr;
    QLabel* m_detCountValue = nullptr;
    QLabel* m_preValue = nullptr;
    QLabel* m_inferValue = nullptr;
    QLabel* m_postValue = nullptr;
    QPushButton* m_videoBtn = nullptr;
    QPushButton* m_cameraBtn = nullptr;
    QPushButton* m_stopBtn = nullptr;
    QPushButton* m_resumeBtn = nullptr;
    QPushButton* m_restartBtn = nullptr;

    InputType m_taskInputType{};
    QString m_taskSource;
    QString m_taskModelPath;
    QString m_outputDirectory;
    ExportOptions m_taskExportOptions;
    QString m_taskStatus;
    DetectThread* m_thread = nullptr;
    QString m_modelPath;
    // 记录当前任务是否已报错，避免随后到达的 previewAvailable 把 Error 胶囊覆盖为 Stopped。
    bool m_hasError = false;
};
