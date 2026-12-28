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
class QCloseEvent;
class QResizeEvent;
class DetectThread;
enum class InputType;

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

protected:
    void closeEvent(QCloseEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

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

private:
    void startThread(InputType inputType, const QString& source);
    void launchTask(InputType inputType, const QString& source, const ExportOptions& exportOptions,
                    const QString& modelPath);
    void resetTaskControls(bool running);
    void stopThread();
    void updateFrameDisplay();

    // 路径设置用于新任务，运行中的任务保留启动时的路径。
    QLineEdit* m_modelDisplay = nullptr;
    QLineEdit* m_outputDisplay = nullptr;
    QSlider* m_confidenceSlider = nullptr;
    QSlider* m_nmsSlider = nullptr;
    QLabel* m_confidenceValue = nullptr;
    QLabel* m_nmsValue = nullptr;
    QLabel* m_previewCount = nullptr;
    QComboBox* m_imageExport = nullptr;
    QLabel* m_imageLabel = nullptr;
    QLabel* m_statusLabel = nullptr;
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
    QImage m_lastFrame;
    QString m_modelPath;
};