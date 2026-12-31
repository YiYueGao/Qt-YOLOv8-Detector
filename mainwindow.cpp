#include "mainwindow.h"
#include "detectthread.h"
#include "imageviewer.h"

#include <QCoreApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QComboBox>
#include <QFileDialog>
#include <QMessageBox>
#include <QDir>
#include <QFileInfo>
#include <QLineEdit>
#include <QSlider>
#include <QStandardPaths>
#include <QScrollArea>
#include <QFrame>
#include <QProgressBar>
#include <QStyle>
#include <QSizePolicy>
#include <QCloseEvent>
#include <QPointer>
#include <utility>

MainWindow::MainWindow(QWidget* parent)
    : QMainWindow(parent) {
    setWindowTitle(QStringLiteral("YOLOv8 Studio"));
    resize(1280, 820);
    setMinimumSize(1040, 680);

    auto* central = new QWidget(this);
    central->setObjectName(QStringLiteral("appRoot"));
    setCentralWidget(central);

    // 外层只负责三段结构：slim header、左右主体、底部统计卡片。
    auto* mainLayout = new QVBoxLayout(central);
    mainLayout->setContentsMargins(16, 16, 16, 16);
    mainLayout->setSpacing(12);

    // 顶部标题与状态胶囊：模型名和状态都只做展示，不参与检测逻辑。
    auto* header = new QWidget(central);
    header->setObjectName(QStringLiteral("appHeader"));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(0, 0, 0, 0);
    headerLayout->setSpacing(10);

    auto* titleColumn = new QVBoxLayout();
    titleColumn->setContentsMargins(0, 0, 0, 0);
    titleColumn->setSpacing(1);
    auto* appTitle = new QLabel(QStringLiteral("YOLOv8 Studio"), header);
    appTitle->setObjectName(QStringLiteral("appTitle"));
    auto* appSubtitle = new QLabel(QStringLiteral("本地 ONNX 目标检测"), header);
    appSubtitle->setObjectName(QStringLiteral("appSubtitle"));
    titleColumn->addWidget(appTitle);
    titleColumn->addWidget(appSubtitle);
    headerLayout->addLayout(titleColumn);
    headerLayout->addStretch(1);

    m_modelNameLabel = new QLabel(QStringLiteral("未选择模型"), header);
    m_modelNameLabel->setObjectName(QStringLiteral("modelNameLabel"));
    m_modelNameLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_modelNameLabel->setMaximumWidth(280);
    m_modelNameLabel->setTextFormat(Qt::PlainText);
    headerLayout->addWidget(m_modelNameLabel);

    m_statusPill = new QLabel(QStringLiteral("Ready"), header);
    m_statusPill->setObjectName(QStringLiteral("statusPill"));
    m_statusPill->setProperty("state", QStringLiteral("ready"));
    m_statusPill->setAlignment(Qt::AlignCenter);
    m_statusPill->setMinimumWidth(76);
    headerLayout->addWidget(m_statusPill);
    mainLayout->addWidget(header);

    // 主体左右布局：左侧固定宽度滚动参数卡，右侧画布吃掉全部剩余空间。
    auto* bodyLayout = new QHBoxLayout();
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(14);

    auto* sideScroll = new QScrollArea(central);
    sideScroll->setObjectName(QStringLiteral("sideScroll"));
    sideScroll->setFixedWidth(316);
    sideScroll->setWidgetResizable(true);
    sideScroll->setFrameShape(QFrame::NoFrame);
    sideScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    sideScroll->viewport()->setObjectName(QStringLiteral("sideViewport"));
    sideScroll->viewport()->setAutoFillBackground(false);

    auto* sidePanel = new QWidget(sideScroll);
    sidePanel->setObjectName(QStringLiteral("sidePanel"));
    sidePanel->setAutoFillBackground(false);
    auto* sideLayout = new QVBoxLayout(sidePanel);
    sideLayout->setContentsMargins(0, 0, 6, 0);
    sideLayout->setSpacing(12);
    sideScroll->setWidget(sidePanel);

    // 所有左侧分组共用白卡片外观，只通过 cardId 标记用途。
    const auto addCard = [&](const QString& cardId, const QString& title) -> QVBoxLayout* {
        auto* card = new QFrame(sidePanel);
        card->setObjectName(QStringLiteral("card"));
        card->setProperty("cardId", cardId);
        auto* cardLayout = new QVBoxLayout(card);
        cardLayout->setContentsMargins(14, 14, 14, 14);
        cardLayout->setSpacing(10);
        auto* titleLabel = new QLabel(title, card);
        titleLabel->setObjectName(QStringLiteral("cardTitle"));
        cardLayout->addWidget(titleLabel);
        sideLayout->addWidget(card);
        return cardLayout;
    };

    // 卡片 1：输入源。按钮文案缩短，但原槽函数和连接保持不动。
    auto* inputLayout = addCard(QStringLiteral("input"), QStringLiteral("输入源"));
    auto* inputGrid = new QGridLayout();
    inputGrid->setContentsMargins(0, 0, 0, 0);
    inputGrid->setHorizontalSpacing(8);
    inputGrid->setVerticalSpacing(8);
    auto* imageBtn = new QPushButton(QStringLiteral("图片"), sidePanel);
    imageBtn->setObjectName(QStringLiteral("imageBtn"));
    imageBtn->setToolTip(QStringLiteral("打开图片"));
    auto* imageDirectoryBtn = new QPushButton(QStringLiteral("文件夹"), sidePanel);
    imageDirectoryBtn->setObjectName(QStringLiteral("folderBtn"));
    imageDirectoryBtn->setToolTip(QStringLiteral("打开图片文件夹"));
    m_videoBtn = new QPushButton(QStringLiteral("视频"), sidePanel);
    m_videoBtn->setObjectName(QStringLiteral("videoBtn"));
    m_videoBtn->setToolTip(QStringLiteral("打开视频"));
    m_cameraBtn = new QPushButton(QStringLiteral("摄像头"), sidePanel);
    m_cameraBtn->setObjectName(QStringLiteral("cameraBtn"));
    m_cameraBtn->setToolTip(QStringLiteral("打开摄像头"));
    for (QPushButton* button : {imageBtn, imageDirectoryBtn, m_videoBtn, m_cameraBtn}) {
        button->setMinimumHeight(36);
    }
    inputGrid->addWidget(imageBtn, 0, 0);
    inputGrid->addWidget(imageDirectoryBtn, 0, 1);
    inputGrid->addWidget(m_videoBtn, 1, 0);
    inputGrid->addWidget(m_cameraBtn, 1, 1);
    inputGrid->setColumnStretch(0, 1);
    inputGrid->setColumnStretch(1, 1);
    inputLayout->addLayout(inputGrid);

    m_stopBtn = new QPushButton(QStringLiteral("停止"), sidePanel);
    m_stopBtn->setObjectName(QStringLiteral("danger"));
    m_stopBtn->setMinimumHeight(36);
    inputLayout->addWidget(m_stopBtn);

    // 继续/重新开始沿用原显隐规则，只在暂停边界出现。
    auto* pauseLayout = new QHBoxLayout();
    pauseLayout->setContentsMargins(0, 0, 0, 0);
    pauseLayout->setSpacing(8);
    m_resumeBtn = new QPushButton(QStringLiteral("继续"), sidePanel);
    m_resumeBtn->setObjectName(QStringLiteral("primary"));
    m_resumeBtn->setMinimumHeight(36);
    m_restartBtn = new QPushButton(QStringLiteral("重新开始"), sidePanel);
    m_restartBtn->setObjectName(QStringLiteral("restartBtn"));
    m_restartBtn->setMinimumHeight(36);
    pauseLayout->addWidget(m_resumeBtn, 1);
    pauseLayout->addWidget(m_restartBtn, 1);
    inputLayout->addLayout(pauseLayout);

    // 卡片 2：模型与输出。路径仍为只读，类别文件规则保持自动加载。
    auto* modelLayout = addCard(QStringLiteral("model"), QStringLiteral("模型与输出"));
    const auto addPathRow = [&](const QString& caption, const QString& editName,
                                const QString& buttonName, QLineEdit*& edit, auto slot) {
        auto* captionLabel = new QLabel(caption, sidePanel);
        captionLabel->setObjectName(QStringLiteral("fieldLabel"));
        modelLayout->addWidget(captionLabel);

        auto* row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        edit = new QLineEdit(sidePanel);
        edit->setObjectName(editName);
        edit->setReadOnly(true);
        edit->setPlaceholderText(QStringLiteral("未选择"));
        auto* button = new QPushButton(QStringLiteral("浏览"), sidePanel);
        button->setObjectName(buttonName);
        button->setToolTip(QStringLiteral("选择%1").arg(caption));
        button->setAccessibleName(QStringLiteral("选择%1").arg(caption));
        button->setFixedWidth(64);
        button->setMinimumHeight(36);
        row->addWidget(edit, 1);
        row->addWidget(button, 0);
        modelLayout->addLayout(row);
        connect(button, &QPushButton::clicked, this, slot);
    };
    addPathRow(QStringLiteral("模型文件"), QStringLiteral("modelDisplay"),
               QStringLiteral("modelBrowseBtn"), m_modelDisplay, &MainWindow::chooseModel);

    // 仅提示自动类别规则；不提供手动类别文件覆盖，避免改变既有加载语义。
    m_classHint = new QLabel(QStringLiteral("类别：自动加载模型目录 classes.txt"), sidePanel);
    m_classHint->setObjectName(QStringLiteral("muted"));
    m_classHint->setWordWrap(true);
    modelLayout->addWidget(m_classHint);

    addPathRow(QStringLiteral("输出目录"), QStringLiteral("outputDisplay"),
               QStringLiteral("outputBrowseBtn"), m_outputDisplay, &MainWindow::chooseOutputDirectory);

    auto* exportLabel = new QLabel(QStringLiteral("保存标注图（仅图片）"), sidePanel);
    exportLabel->setObjectName(QStringLiteral("fieldLabel"));
    modelLayout->addWidget(exportLabel);
    m_imageExport = new QComboBox(sidePanel);
    m_imageExport->setObjectName(QStringLiteral("exportFormat"));
    m_imageExport->setMinimumHeight(36);
    m_imageExport->addItem(QStringLiteral("图片：仅预览"));
    m_imageExport->addItem(QStringLiteral("图片：保存 PNG + CSV"), static_cast<int>(ExportFormat::Csv));
    m_imageExport->addItem(QStringLiteral("图片：保存 PNG + JSON"), static_cast<int>(ExportFormat::Json));
    modelLayout->addWidget(m_imageExport);

    // 卡片 3：推理参数。数值仍以百分位整数提交，运行时立即生效。
    auto* paramsLayout = addCard(QStringLiteral("params"), QStringLiteral("推理参数"));
    const auto addThreshold = [&](const QString& name, int initial, const QString& sliderName,
                                  const QString& valueName, QSlider*& slider, QLabel*& value) {
        auto* row = new QHBoxLayout();
        row->setContentsMargins(0, 0, 0, 0);
        row->setSpacing(8);
        auto* nameLabel = new QLabel(name, sidePanel);
        nameLabel->setObjectName(QStringLiteral("fieldLabel"));
        row->addWidget(nameLabel);
        row->addStretch(1);
        value = new QLabel(sidePanel);
        value->setObjectName(valueName);
        value->setAlignment(Qt::AlignCenter);
        row->addWidget(value);
        paramsLayout->addLayout(row);

        slider = new QSlider(Qt::Horizontal, sidePanel);
        slider->setObjectName(sliderName);
        slider->setAccessibleName(name);
        slider->setRange(0, 100);
        slider->setValue(initial);
        slider->setTracking(true);
        paramsLayout->addWidget(slider);
        connect(slider, &QSlider::valueChanged, this, &MainWindow::updateThresholds);
    };
    addThreshold(QStringLiteral("置信度"), 25, QStringLiteral("confidenceSlider"),
                 QStringLiteral("confidenceValue"), m_confidenceSlider, m_confidenceValue);
    addThreshold(QStringLiteral("NMS"), 45, QStringLiteral("nmsSlider"),
                 QStringLiteral("nmsValue"), m_nmsSlider, m_nmsValue);

    m_previewCount = new QLabel(QStringLiteral("当前画面：-- 个框"), sidePanel);
    m_previewCount->setObjectName(QStringLiteral("previewCount"));
    m_previewCount->setAlignment(Qt::AlignCenter);
    m_previewCount->setWordWrap(true);
    paramsLayout->addWidget(m_previewCount);

    // 让三张卡片在垂直空间富余时保持顶部对齐，不被迫等分拉伸。
    sideLayout->addStretch(1);

    // 右侧画布列：自绘 ImageViewer 负责圆角深色背景、占位文案与等比居中绘制。
    auto* viewerColumn = new QVBoxLayout();
    viewerColumn->setContentsMargins(0, 0, 0, 0);
    viewerColumn->setSpacing(10);
    auto* viewerHeader = new QHBoxLayout();
    viewerHeader->setContentsMargins(0, 0, 0, 0);
    viewerHeader->setSpacing(8);
    auto* viewerTitle = new QLabel(QStringLiteral("检测画面"), central);
    viewerTitle->setObjectName(QStringLiteral("viewerTitle"));
    auto* viewerMeta = new QLabel(QStringLiteral("实时预览"), central);
    viewerMeta->setObjectName(QStringLiteral("muted"));
    viewerHeader->addWidget(viewerTitle);
    viewerHeader->addStretch(1);
    viewerHeader->addWidget(viewerMeta);
    viewerColumn->addLayout(viewerHeader);

    m_imageViewer = new ImageViewer(central);
    m_imageViewer->setObjectName(QStringLiteral("imageViewer"));
    m_imageViewer->setMinimumSize(360, 240);
    viewerColumn->addWidget(m_imageViewer, 1);

    bodyLayout->addWidget(sideScroll);
    bodyLayout->addLayout(viewerColumn, 1);
    mainLayout->addLayout(bodyLayout, 1);

    // 底部统计卡片：进度行按输入类型显隐，五个指标块等宽排列。
    auto* footer = new QFrame(central);
    footer->setObjectName(QStringLiteral("card"));
    footer->setProperty("cardId", QStringLiteral("stats"));
    auto* footerLayout = new QVBoxLayout(footer);
    footerLayout->setContentsMargins(14, 12, 14, 12);
    footerLayout->setSpacing(10);

    // 第一步先搭好进度行，真实进度在第二步接入遥测后显示。
    m_progressPanel = new QWidget(footer);
    m_progressPanel->setObjectName(QStringLiteral("progressPanel"));
    auto* progressLayout = new QVBoxLayout(m_progressPanel);
    progressLayout->setContentsMargins(0, 0, 0, 0);
    progressLayout->setSpacing(6);
    auto* progressHeader = new QHBoxLayout();
    progressHeader->setContentsMargins(0, 0, 0, 0);
    auto* progressCaption = new QLabel(QStringLiteral("处理进度"), m_progressPanel);
    progressCaption->setObjectName(QStringLiteral("fieldLabel"));
    m_progressCount = new QLabel(QStringLiteral("—"), m_progressPanel);
    m_progressCount->setObjectName(QStringLiteral("progressCount"));
    progressHeader->addWidget(progressCaption);
    progressHeader->addStretch(1);
    progressHeader->addWidget(m_progressCount);
    m_progressBar = new QProgressBar(m_progressPanel);
    m_progressBar->setObjectName(QStringLiteral("progressBar"));
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressBar->setTextVisible(false);
    m_progressBar->setFixedHeight(8);
    progressLayout->addLayout(progressHeader);
    progressLayout->addWidget(m_progressBar);
    footerLayout->addWidget(m_progressPanel);
    m_progressPanel->hide();

    auto* metricsLayout = new QHBoxLayout();
    metricsLayout->setContentsMargins(0, 0, 0, 0);
    metricsLayout->setSpacing(8);
    const auto addMetricTile = [&](const QString& caption, const QString& valueName, QLabel*& value) {
        auto* tile = new QFrame(footer);
        tile->setObjectName(QStringLiteral("metricTile"));
        auto* tileLayout = new QVBoxLayout(tile);
        tileLayout->setContentsMargins(12, 8, 12, 8);
        tileLayout->setSpacing(2);
        auto* captionLabel = new QLabel(caption, tile);
        captionLabel->setObjectName(QStringLiteral("metricLabel"));
        value = new QLabel(QStringLiteral("--"), tile);
        value->setObjectName(valueName);
        tileLayout->addWidget(captionLabel);
        tileLayout->addWidget(value);
        metricsLayout->addWidget(tile, 1);
    };
    addMetricTile(QStringLiteral("FPS"), QStringLiteral("fpsValue"), m_fpsValue);
    addMetricTile(QStringLiteral("检测数量"), QStringLiteral("detCountValue"), m_detCountValue);
    addMetricTile(QStringLiteral("预处理 (ms)"), QStringLiteral("preValue"), m_preValue);
    addMetricTile(QStringLiteral("推理 (ms)"), QStringLiteral("inferValue"), m_inferValue);
    addMetricTile(QStringLiteral("后处理 (ms)"), QStringLiteral("postValue"), m_postValue);
    footerLayout->addLayout(metricsLayout);

    // 长路径/批量汇总不撑高布局；单行裁剪并通过 tooltip 提供完整文字。
    m_statusLabel = new QLabel(QStringLiteral("Ready"), footer);
    m_statusLabel->setObjectName(QStringLiteral("statusLabel"));
    m_statusLabel->setTextFormat(Qt::PlainText);
    m_statusLabel->setWordWrap(false);
    m_statusLabel->setMinimumWidth(0);
    m_statusLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    footerLayout->addWidget(m_statusLabel);
    mainLayout->addWidget(footer);

    // 从程序目录查找随包提供的模型，不依赖启动时的工作目录。
    // 这里只预选路径，实际加载仍在启动检测后的工作线程中执行。
    const QString defaultModel = QDir(QCoreApplication::applicationDirPath())
        .filePath(QStringLiteral("models/yolov8n.onnx"));
    if (QFileInfo(defaultModel).isFile()) {
        m_modelPath = defaultModel;
        m_modelDisplay->setText(QDir::toNativeSeparators(m_modelPath));
        m_modelDisplay->setCursorPosition(0);
    } else {
        m_modelDisplay->setPlaceholderText(QStringLiteral("未找到默认模型，请手动选择"));
    }

    // 默认写入用户文档目录，避免发布目录只读；仅在启动导出任务时创建。
    const QString documents = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    m_outputDirectory = QDir(documents.isEmpty() ? QDir::homePath() : documents)
        .filePath(QStringLiteral("YOLO Results"));
    m_outputDisplay->setText(QDir::toNativeSeparators(m_outputDirectory));
    m_outputDisplay->setCursorPosition(0);

    updateThresholds();
    refreshModelInfo();
    resetMetricValues();
    resetTaskControls(false);
    setRunState(RunState::Ready);
    setStatusDetail(QStringLiteral("Ready"));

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

void MainWindow::refreshModelInfo()
{
    // 只读取模型文件名和 classes.txt 是否存在，用提示文字解释自动加载规则。
    const QFileInfo info(m_modelPath);
    if (m_modelPath.isEmpty() || !info.isFile()) {
        m_modelNameLabel->setText(QStringLiteral("未选择模型"));
        m_modelNameLabel->setToolTip(QStringLiteral("请选择 ONNX 模型"));
        m_classHint->setText(QStringLiteral("类别：选择模型后自动加载同目录 classes.txt"));
        m_classHint->setToolTip(QString());
        return;
    }

    m_modelNameLabel->setText(QStringLiteral("模型 · %1").arg(info.fileName()));
    m_modelNameLabel->setToolTip(QDir::toNativeSeparators(info.absoluteFilePath()));
    const QString classesPath = QDir(info.absolutePath()).filePath(QStringLiteral("classes.txt"));
    if (QFileInfo(classesPath).isFile()) {
        m_classHint->setText(QStringLiteral("类别：自动加载模型目录 classes.txt"));
        m_classHint->setToolTip(QDir::toNativeSeparators(classesPath));
    } else {
        m_classHint->setText(QStringLiteral("类别：未发现 classes.txt，使用内置 COCO80"));
        m_classHint->setToolTip(QStringLiteral("未找到：%1").arg(QDir::toNativeSeparators(classesPath)));
    }
}

void MainWindow::setRunState(RunState state)
{
    // QSS 通过动态属性匹配状态颜色，切换属性后必须重新 polish 才会生效。
    QString stateName = QStringLiteral("ready");
    QString text = QStringLiteral("Ready");
    switch (state) {
    case RunState::Ready:
        break;
    case RunState::Running:
        stateName = QStringLiteral("running");
        text = QStringLiteral("Running");
        break;
    case RunState::Paused:
        stateName = QStringLiteral("paused");
        text = QStringLiteral("Paused");
        break;
    case RunState::Stopped:
        stateName = QStringLiteral("stopped");
        text = QStringLiteral("Stopped");
        break;
    case RunState::Error:
        stateName = QStringLiteral("error");
        text = QStringLiteral("Error");
        break;
    }
    m_statusPill->setText(text);
    m_statusPill->setProperty("state", stateName);
    m_statusPill->style()->unpolish(m_statusPill);
    m_statusPill->style()->polish(m_statusPill);
    m_statusPill->update();
}

void MainWindow::setStatusDetail(const QString& text)
{
    // 布局按单行裁剪文字，完整信息始终保留在 tooltip 中。
    m_statusLabel->setText(text);
    m_statusLabel->setToolTip(text);
}

void MainWindow::resetMetricValues()
{
    // 新任务尚未产生遥测前统一显示占位符，避免残留上一任务数字。
    for (QLabel* value : {m_fpsValue, m_detCountValue, m_preValue, m_inferValue, m_postValue}) {
        value->setText(QStringLiteral("--"));
    }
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
    m_modelDisplay->setCursorPosition(0);
    refreshModelInfo();
}

void MainWindow::chooseOutputDirectory()
{
    // 默认目录尚未创建时，从其上一级打开对话框，不提前写盘。
    const QString initialDirectory = QDir(m_outputDirectory).exists()
        ? m_outputDirectory : QFileInfo(m_outputDirectory).absolutePath();
    const QString path = QFileDialog::getExistingDirectory(this, QStringLiteral("选择检测结果输出目录"),
        QDir(initialDirectory).exists() ? initialDirectory : QDir::homePath());
    if (path.isEmpty()) return;
    m_outputDirectory = path;
    m_outputDisplay->setText(QDir::toNativeSeparators(path));
    m_outputDisplay->setCursorPosition(0);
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
        setStatusDetail(QStringLiteral("正在暂停，等待当前图片或帧处理完成…"));
        return;
    }
    stopThread();
    resetTaskControls(false);
    setRunState(RunState::Stopped);
    setStatusDetail(QStringLiteral("Stopped"));
    // 停止后不再让摄像头/视频的忙碌动画继续转动，进度数字也不再代表当前任务。
    m_progressPanel->hide();
    m_progressCount->setText(QStringLiteral("—"));
}

void MainWindow::resumeDetection()
{
    if (!m_thread || !m_resumeBtn->isEnabled()) return;
    resetTaskControls(true);
    setRunState(RunState::Running);
    setStatusDetail(m_taskStatus);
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
            // 仅图片导出使用当前目录；纯预览不创建目录，也不写盘。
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
    // 尚未创建的默认目录按需建立；预览和视频的导出目录为空，不触碰磁盘。
    if (!exportOptions.directory.isEmpty() && !QDir().mkpath(exportOptions.directory)) {
        QMessageBox::warning(this, QStringLiteral("输出目录不可用"),
            QStringLiteral("无法创建输出目录：%1\n请检查权限，或手动选择其他输出目录。")
                .arg(QDir::toNativeSeparators(exportOptions.directory)));
        return;
    }
    stopThread();
    resetTaskControls(false);
    m_hasError = false;
    setRunState(RunState::Running);
    setStatusDetail(QStringLiteral("Running..."));
    m_previewCount->setText(QStringLiteral("当前画面：-- 个框"));
    resetMetricValues();
    m_progressPanel->hide();
    m_progressBar->setRange(0, 100);
    m_progressBar->setValue(0);
    m_progressCount->setText(QStringLiteral("—"));
    m_imageViewer->clearImage();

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
        setRunState(RunState::Paused);
        setStatusDetail(QStringLiteral("已暂停 | %1").arg(m_taskStatus));
    });
    // 处理结束后保留预览线程，但退出时仍走统一的 stop → wait → deleteLater。
    connect(m_thread, &DetectThread::previewAvailable, this, [this, thread] {
        if (!thread || thread.data() != m_thread) return;
        resetTaskControls(false);
        m_stopBtn->setText(QStringLiteral("结束预览"));
        m_stopBtn->setEnabled(true);
        // 导出失败等错误已经让工具层发出 errorOccurred；此时保留 Error 状态直到新任务启动。
        if (!m_hasError) setRunState(RunState::Stopped);
    });
    connect(m_thread, &DetectThread::previewCountChanged, this, [this, thread](int count) {
        if (thread && thread.data() == m_thread) {
            m_previewCount->setText(QStringLiteral("当前画面：%1 个框").arg(count));
        }
    });
    connect(m_thread, &DetectThread::progressUpdated, this, [this, thread](int current, int total) {
        if (thread && thread.data() == m_thread) onProgress(current, total);
    });
    connect(m_thread, &DetectThread::metricsUpdated, this,
            [this, thread](double fps, int detections, double preMs, double inferMs, double postMs) {
        if (thread && thread.data() == m_thread) onMetrics(fps, detections, preMs, inferMs, postMs);
    });
    connect(m_thread, &QThread::finished, this, [this, thread] {
        if (thread && thread.data() == m_thread) resetTaskControls(false);
    });
    resetTaskControls(true);
    setStatusDetail(m_taskStatus);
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
    // 仅把工作线程已深拷贝的 QImage 交给画布；ImageViewer 隐式共享保存，缩放全部留到 paintEvent。
    m_imageViewer->setImage(image);
}

void MainWindow::onStats(QString text) {
    m_taskStatus = std::move(text);
    if (m_stopBtn->isEnabled() && !m_resumeBtn->isEnabled()) {
        setStatusDetail(m_taskStatus);
    }
}

void MainWindow::onError(QString message) {
    m_hasError = true;
    setRunState(RunState::Error);
    setStatusDetail(QStringLiteral("Error"));
    m_progressPanel->hide();
    QMessageBox::warning(this, QStringLiteral("错误"), message);
}

void MainWindow::onProgress(int current, int total)
{
    // 单张图片沿用隐藏进度行；文件夹和视频显示 x / y，无法取得总数时退化为忙碌动画。
    if (m_taskInputType == InputType::Image) return;
    m_progressPanel->show();
    if (total > 0) {
        const int boundedCurrent = qBound(0, current, total);
        m_progressBar->setRange(0, total);
        m_progressBar->setValue(boundedCurrent);
        m_progressCount->setText(QStringLiteral("%1 / %2").arg(boundedCurrent).arg(total));
    } else {
        m_progressBar->setRange(0, 0);
        m_progressCount->setText(QStringLiteral("运行中…"));
    }
}

void MainWindow::onMetrics(double fps, int detections, double preMs, double inferMs, double postMs)
{
    // 只消费结构化遥测数字，不解析本地化的 statsUpdated 文本，也不在 UI 层触碰任何检测数据。
    const auto formatMs = [](double value) {
        return QString::number(value, 'f', 1);
    };
    m_fpsValue->setText(fps < 0.0 ? QStringLiteral("--") : QString::number(fps, 'f', 1));
    m_detCountValue->setText(QString::number(detections));
    m_preValue->setText(formatMs(preMs));
    m_inferValue->setText(formatMs(inferMs));
    m_postValue->setText(formatMs(postMs));
}

void MainWindow::closeEvent(QCloseEvent* event) {
    stopThread();
    QMainWindow::closeEvent(event);
}
