#include "detectthread.h"
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QTemporaryDir>
#include <QTimer>
#include <QFile>
#include <cstdio>

// 使用程序实际线程和发布目录的 DLL；对比同一张图重筛前后的框数。
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    if (argc < 3) return 1;
    QTemporaryDir dir;
    if (!dir.isValid()) return 1;
    QString model = dir.filePath(QStringLiteral("模型.onnx"));
    if (!QFile::copy(QString::fromLocal8Bit(argv[1]), model)) return 1;
    QString input = QString::fromLocal8Bit(argv[2]);
    DetectThread thread(model, InputType::Image, input, nullptr, {dir.path(), ExportFormat::Csv});
    QEventLoop loop;
    int phase = 0;
    int count = -1;
    int frames = 0;
    bool ok = false;
    QObject::connect(&thread, &DetectThread::errorOccurred, &loop, [&](const QString& text) {
        qWarning().noquote() << text;
        loop.quit();
    });
    QObject::connect(&thread, &DetectThread::frameReady, &loop, [&](QImage image) {
        if (!image.isNull()) ++frames;
    });
    QObject::connect(&thread, &DetectThread::previewAvailable, &loop, [&] {
        if (count != 1 || frames != 1) { loop.quit(); return; }
        phase = 1;
        thread.setThresholds(100, 45);
    });
    QObject::connect(&thread, &DetectThread::previewCountChanged, &loop, [&](int value) {
        count = value;
        if (phase == 1) {
            if (count != 0) { loop.quit(); return; }
            phase = 2;
            thread.setThresholds(25, 100);
        } else if (phase == 2) {
            ok = count > 1 && frames == 3 && !QDir(dir.path()).entryList({"yolo-*"}, QDir::Dirs).isEmpty();
            loop.quit();
        }
    });
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    thread.start();
    loop.exec();
    thread.stop();
    thread.wait();
    if (!ok) return 2;
    puts("PASS: Unicode model path, CSV export, confidence 1->0, NMS restores overlapping boxes");

    // 空模型应发送错误并平稳结束线程。
    QString broken = dir.filePath("broken.onnx");
    { QFile file(broken); if (!file.open(QIODevice::WriteOnly)) return 3; }
    DetectThread invalid(broken, InputType::Image, input);
    bool gotError = false;
    QObject::connect(&invalid, &DetectThread::errorOccurred, &loop, [&](const QString& text) {
        gotError = text.contains(broken) && text.contains(QStringLiteral("为空"));
    });
    QObject::connect(&invalid, &QThread::finished, &loop, &QEventLoop::quit);
    invalid.start();
    loop.exec();
    invalid.stop();
    invalid.wait();
    if (!gotError) return 4;
    puts("PASS: empty model returns a clear error");

    // 可选视频样本：在首帧后暂停，确认重筛无需读下一帧，再继续至结束。
    const QString videoPath = argc < 4 ? dir.filePath("sample.avi") : QString::fromLocal8Bit(argv[3]);
    if (argc < 4) {
        const auto frame = cv::imread(input.toStdString());
        cv::VideoWriter writer(videoPath.toStdString(), cv::CAP_FFMPEG,
            cv::VideoWriter::fourcc('M', 'J', 'P', 'G'), 10, frame.size());
        if (!writer.isOpened()) return 6;
        for (int i = 0; i < 8; ++i) writer.write(frame);
    }
    DetectThread video(model, InputType::Video, videoPath);
    int videoFrames = 0;
    int pausedFrames = 0;
    bool resumed = false;
    bool videoDone = false;
    QObject::connect(&video, &DetectThread::errorOccurred, &loop, [&](const QString& text) {
        qWarning().noquote() << text;
        loop.quit();
    });
    QObject::connect(&video, &DetectThread::frameReady, &loop, [&](QImage) {
        if (++videoFrames == 1) video.requestPause();
    });
    QObject::connect(&video, &DetectThread::pausedAtBoundary, &loop, [&] {
        pausedFrames = videoFrames;
        video.setThresholds(100, 45);
    });
    QObject::connect(&video, &DetectThread::previewCountChanged, &loop, [&](int detections) {
        if (!resumed && pausedFrames && videoFrames == pausedFrames + 1 && detections == 0) {
            resumed = true;
            video.resume();
        }
    });
    QObject::connect(&video, &DetectThread::previewAvailable, &loop, [&] {
        videoDone = resumed && videoFrames > pausedFrames + 1;
        loop.quit();
    });
    QTimer::singleShot(15000, &loop, &QEventLoop::quit);
    video.start();
    loop.exec();
    video.stop();
    video.wait();
    if (!videoDone) return 5;
    puts("PASS: video decoding, pause, cached redraw and resume");
}
