#include "mainwindow.h"
#include "detectthread.h"

#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QSlider>
#include <QCloseEvent>
#include <QResizeEvent>
#include <QPixmap>
#include <QPointer>
#include <utility>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("YOLOv8 Qt Widgets Demo"));
    resize(1000, 720);

    auto* central = new QWidget(this);
    setCentralWidget(central);

    auto* mainLayout = new QVBoxLayout(central);

    // 路径可以提前选择，完整路径可滚动查看和复制。
    const auto addPath = [&](const QString& name, QLineEdit*& display, auto slot) {
        auto* row = new QHBoxLayout();
        auto* button = new QPushButton(name, central);
        display = new QLineEdit(central);
        display->setReadOnly(true);
        display->setPlaceholderText(QStringLiteral("未选择"));
        row->addWidget(button);
        row->addWidget(display, 1);
        mainLayout->addLayout(row);
        connect(button, &QPushButton::clicked, this, slot);
    };
    addPath(QStringLiteral("选择模型"), m_modelDisplay, &MainWindow::chooseModel);
    addPath(QStringLiteral("选择输出目录"), m_outputDisplay, &MainWindow::chooseOutputDirectory);

    // 使用百分位整数传递阈值，滑块移动过程中持续提交最新值。
    auto* thresholds = new QHBoxLayout();
    const auto addThreshold = [&](const QString& name, int initial, QSlider*& slider, QLabel*& value) {
        thresholds->addWidget(new QLabel(name, central));
        slider = new QSlider(Qt::Horizontal, central);
        slider->setAccessibleName(name);
        slider->setRange(0, 100);
        slider->setValue(initial);
        slider->setTracking(true);
        thresholds->addWidget(slider, 1);
        value = new QLabel(central);
        thresholds->addWidget(value);
        connect(slider, &QSlider::valueChanged, this, &MainWindow::updateThresholds);
    };
    addThreshold(QStringLiteral("置信度"), 25, m_confidenceSlider, m_confidenceValue);
    addThreshold(QStringLiteral("NMS"), 45, m_nmsSlider, m_nmsValue);
    m_previewCount = new QLabel(central);
    thresholds->addWidget(m_previewCount);
    updateThresholds();
    mainLayout->addLayout(thresholds);

    m_imageLabel = new QLabel(QStringLiteral("等待输入..."), central);
    m_imageLabel->setAlignment(Qt::AlignCenter);
    m_imageLabel->setMinimumSize(800, 560);
    m_imageLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_imageLabel->setStyleSheet(QStringLiteral("background-color: #202020; color: #dddddd;"));
    mainLayout->addWidget(m_imageLabel, 1);

    m_statusLabel = new QLabel(QStringLiteral("Ready"), central);
    mainLayout->addWidget(m_statusLabel);

    auto* btnLayout = new QHBoxLayout();
    m_videoBtn = new QPushButton(QStringLiteral("打开视频"), central);
    m_cameraBtn = new QPushButton(QStringLiteral("打开摄像头"), central);
    m_stopBtn = new QPushButton(QStringLiteral("停止"), central);

    auto* imageBtn = new QPushButton(QStringLiteral("打开图片"), central);
    auto* imageDirectoryBtn = new QPushButton(QStringLiteral("打开图片文件夹"), central);
    btnLayout->addWidget(imageBtn);
    btnLayout->addWidget(imageDirectoryBtn);
    btnLayout->addWidget(m_videoBtn);
    btnLayout->addWidget(m_cameraBtn);
    btnLayout->addWidget(m_stopBtn);
    m_imageExport = new QComboBox(central);
    m_imageExport->addItem(QStringLiteral("图片：仅预览"));
    m_imageExport->addItem(QStringLiteral("图片：保存 PNG + CSV"), static_cast<int>(ExportFormat::Csv));
    m_imageExport->addItem(QStringLiteral("图片：保存 PNG + JSON"), static_cast<int>(ExportFormat::Json));
    btnLayout->addWidget(m_imageExport);
    btnLayout->addStretch();

    mainLayout->addLayout(btnLayout);

    auto* pauseLayout = new QHBoxLayout();
    m_resumeBtn = new QPushButton(QStringLiteral("继续"), central);
    m_restartBtn = new QPushButton(QStringLiteral("重新开始"), central);
    pauseLayout->addWidget(m_resumeBtn);
    pauseLayout->addWidget(m_restartBtn);
    pauseLayout->addStretch();
    mainLayout->addLayout(pauseLayout);
    resetTaskControls(false);

    connect(m_resumeBtn, &QPushButton::clicked, this, &MainWindow::resumeDetection);
    connect(m_restartBtn, &QPushButton::clicked, this, &MainWindow::restartDetection);
    connect(imageBtn, &QPushButton::clicked, this, &MainWindow::openImage);
    connect(imageDirectoryBtn, &QPushButton::clicked, this, &MainWindow::openImageDirectory);
    connect(m_videoBtn, &QPushButton::clicked, this, &MainWindow::openVideo);
    connect(m_cameraBtn, &QPushButton::clicked, this, &MainWindow::openCamera);
    connect(m_stopBtn, &QPushButton::clicked, this, &MainWindow::stopDetection);
}

MainWindow::~MainWindow() {
    stopThread();
}

void MainWindow::chooseModel()
{
    // 取消选择时保留原设置，已启动的任务不换模型。
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("选择 ONNX 模型"),
        m_modelPath.isEmpty() ? QDir::homePath() : QFileInfo(m_modelPath).absolutePath(),
        QStringLiteral("ONNX 模型 (*.onnx)"));
    if (path.isEmpty()) return;
    m_modelPath = path;
    m_modelDisplay->setText(QDir::toNativeSeparators(path));
}

void MainWindow::chooseOutputDirectory()
{
    // 预先保存目录选择，同一次打开程序可以复用。
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择检测结果输出目录"),
        m_outputDirectory.isEmpty() ? QDir::homePath() : m_outputDirectory);
    if (path.isEmpty()) return;
    m_outputDirectory = path;
    m_outputDisplay->setText(QDir::toNativeSeparators(path));
}

void MainWindow::updateThresholds()
{
    // 界面只更新数值并通知线程；推理和重画都不在主线程执行。
    const int confidence = m_confidenceSlider->value();
    const int nms = m_nmsSlider->value();
    m_confidenceValue->setText(QString::number(confidence / 100.0, 'f', 2));
    m_nmsValue->setText(QString::number(nms / 100.0, 'f', 2));
    if (m_thread) m_thread->setThresholds(confidence, nms);
}

void MainWindow::openImage()
{
    const QString path = QFileDialog::getOpenFileName(
        this, QStringLiteral("选择图片"), QString(),
        QStringLiteral("图片 (*.jpg *.jpeg *.png *.bmp *.webp *.tif *.tiff);;所有文件 (*)"));
    if (!path.isEmpty()) {
        startThread(InputType::Image, path);
    }
}

void MainWindow::openImageDirectory()
{
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择图片文件夹"));
    if (!path.isEmpty()) {
        startThread(InputType::ImageDirectory, path);
    }
}

void MainWindow::openVideo() {
    const QString path = QFileDialog::getOpenFileName(
        this,
        QStringLiteral("选择视频文件"),
        QString(),
        QStringLiteral("Video Files (*.mp4 *.avi *.mov *.mkv);;All Files (*)")
        );

    if (!path.isEmpty()) {
        startThread(InputType::Video, path);
    }
}

void MainWindow::openCamera() {
    startThread(InputType::Camera, QString());
}

void MainWindow::stopDetection() {
    if (!m_thread || !m_thread->isRunning()) return;
    if (!m_resumeBtn->isEnabled() && m_thread->requestPause()) {
        m_stopBtn->setEnabled(false);
        m_statusLabel->setText(QStringLiteral("正在暂停，等待当前图片或帧处理完成…"));
        return;
    }
    stopThread();
    resetTaskControls(false);
    m_statusLabel->setText(QStringLiteral("Stopped"));
}

void MainWindow::resumeDetection()
{
    if (!m_thread || !m_resumeBtn->isEnabled()) return;
    resetTaskControls(true);
    m_statusLabel->setText(m_taskStatus);
    m_thread->resume();
}

void MainWindow::restartDetection()
{
    if (!m_thread || !m_restartBtn->isEnabled()) return;
    // 重启沿用原任务的模型、输入和导出设置。
    launchTask(m_taskInputType, m_taskSource, m_taskExportOptions, m_taskModelPath);
}

void MainWindow::resetTaskControls(bool running)
{
    m_stopBtn->setText(QStringLiteral("停止"));
    m_stopBtn->setEnabled(running);
    m_resumeBtn->setEnabled(false);
    m_resumeBtn->hide();
    m_restartBtn->setEnabled(false);
    m_restartBtn->hide();
}

void MainWindow::startThread(InputType inputType, const QString& source) {
    ExportOptions exportOptions;
    if (inputType == InputType::Image || inputType == InputType::ImageDirectory) {
        const QVariant format = m_imageExport->currentData();
        if (format.isValid()) {
            exportOptions.format = static_cast<ExportFormat>(format.toInt());
            // 输出目录由主窗口提前选定，纯预览和视频不需要目录。
            if (m_outputDirectory.isEmpty() || !QDir(m_outputDirectory).exists()) {
                QMessageBox::warning(this, QStringLiteral("输出目录不可用"),
                    QStringLiteral("请选择一个存在的输出目录，再启动图片导出。\n当前目录：%1")
                        .arg(m_outputDirectory.isEmpty() ? QStringLiteral("未选择") : m_outputDirectory));
                return;
            }
            exportOptions.directory = m_outputDirectory;
        }
    }
    launchTask(inputType, source, exportOptions, m_modelPath);
}

void MainWindow::launchTask(InputType inputType, const QString& source, const ExportOptions& exportOptions,
                            const QString& modelPath)
{
    // 校验先于停止，配置错误不会丢掉正在预览的任务。
    if (modelPath.isEmpty() || !QFileInfo(modelPath).isFile()) {
        QMessageBox::warning(this, QStringLiteral("模型不可用"),
            modelPath.isEmpty() ? QStringLiteral("请先选择 ONNX 模型，再启动检测。")
                : QStringLiteral("找不到模型文件：%1\n请重新选择模型。").arg(modelPath));
        return;
    }
    stopThread();
    resetTaskControls(false);
    m_previewCount->clear();

    m_taskInputType = inputType;
    m_taskSource = source;
    m_taskModelPath = modelPath;
    m_taskExportOptions = exportOptions;
    m_taskStatus = QStringLiteral("Running...");
    m_thread = new DetectThread(modelPath, inputType, source, this, exportOptions,
                                m_confidenceSlider->value(), m_nmsSlider->value());
    // 停止或切换输入后，忽略上一任务已经排队的界面更新。
    const QPointer<DetectThread> thread(m_thread);
    connect(m_thread, &DetectThread::frameReady, this, [this, thread](QImage image) {
        if (thread && thread.data() == m_thread) onFrame(std::move(image));
    });
    connect(m_thread, &DetectThread::statsUpdated, this, [this, thread](QString text) {
        if (thread && thread.data() == m_thread) onStats(std::move(text));
    });
    connect(m_thread, &DetectThread::errorOccurred, this, [this, thread](QString message) {
        if (thread && thread.data() == m_thread) onError(std::move(message));
    });
    connect(m_thread, &DetectThread::pausedAtBoundary, this, [this, thread] {
        if (!thread || thread.data() != m_thread) return;
        m_stopBtn->setText(QStringLiteral("结束任务"));
        m_stopBtn->setEnabled(true);
        m_resumeBtn->setEnabled(true);
        m_resumeBtn->show();
        m_restartBtn->setEnabled(true);
        m_restartBtn->show();
        m_statusLabel->setText(QStringLiteral("已暂停 | %1").arg(m_taskStatus));
    });
    // 处理结束后保留预览线程，但退出时仍走统一的 stop → wait → deleteLater。
    connect(m_thread, &DetectThread::previewAvailable, this, [this, thread] {
        if (!thread || thread.data() != m_thread) return;
        resetTaskControls(false);
        m_stopBtn->setText(QStringLiteral("结束预览"));
        m_stopBtn->setEnabled(true);
    });
    connect(m_thread, &DetectThread::previewCountChanged, this, [this, thread](int count) {
        if (thread && thread.data() == m_thread) {
            m_previewCount->setText(QStringLiteral("当前画面：%1 个框").arg(count));
        }
    });
    connect(m_thread, &QThread::finished, this, [this, thread] {
        if (thread && thread.data() == m_thread) resetTaskControls(false);
    });
    resetTaskControls(true);
    m_statusLabel->setText(m_taskStatus);
    m_thread->start();
}

void MainWindow::stopThread() {
    if (m_thread) {
        m_thread->stop();
        m_thread->wait();
        m_thread->deleteLater();
        m_thread = nullptr;
    }
}

void MainWindow::onFrame(QImage image) {
    m_lastFrame = std::move(image);
    updateFrameDisplay();
}

void MainWindow::updateFrameDisplay() {
    if (m_lastFrame.isNull() || !m_imageLabel) return;

    const QSize targetSize = m_imageLabel->size();
    if (targetSize.width() <= 0 || targetSize.height() <= 0) return;

    QPixmap pix = QPixmap::fromImage(m_lastFrame);
    m_imageLabel->setPixmap(pix.scaled(targetSize,
                                       Qt::KeepAspectRatio,
                                       Qt::FastTransformation));
}

void MainWindow::onStats(QString text) {
    m_taskStatus = std::move(text);
    if (m_stopBtn->isEnabled() && !m_resumeBtn->isEnabled()) {
        m_statusLabel->setText(m_taskStatus);
    }
}

void MainWindow::onError(QString message) {
    m_statusLabel->setText(QStringLiteral("Error"));
    QMessageBox::warning(this, QStringLiteral("错误"), message);
}

void MainWindow::closeEvent(QCloseEvent* event) {
    stopThread();
    QMainWindow::closeEvent(event);
}

void MainWindow::resizeEvent(QResizeEvent* event) {
    QMainWindow::resizeEvent(event);
    updateFrameDisplay();
}