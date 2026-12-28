#include "exporter.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QUuid>
#include <limits>

namespace {

QByteArray csvField(const QString& value)
{
    QByteArray field = value.toUtf8();
    field.replace("\"", "\"\"");
    return '"' + field + '"';
}

QByteArray csvRows(const ImageExportResult& result, const QString& imagePath)
{
    const QByteArray prefix = csvField(result.fileName) + ',' + csvField(imagePath) + ',';
    if (result.detections.empty()) return prefix + ",,,,,,\r\n";

    QByteArray rows;
    for (const auto& d : result.detections) {
        rows += prefix + csvField(QString::fromStdString(d.className)) + ',' +
                QByteArray::number(d.classId) + ',' +
                QByteArray::number(d.score, 'g', std::numeric_limits<float>::max_digits10) + ',' +
                QByteArray::number(d.box.x) + ',' + QByteArray::number(d.box.y) + ',' +
                QByteArray::number(d.box.width) + ',' + QByteArray::number(d.box.height) + "\r\n";
    }
    return rows;
}

QByteArray jsonImage(const ImageExportResult& result, const QString& imagePath)
{
    QJsonArray detections;
    for (const auto& d : result.detections) {
        detections.append(QJsonObject{
            {QStringLiteral("class_name"), QString::fromStdString(d.className)},
            {QStringLiteral("class_id"), d.classId},
            {QStringLiteral("confidence"), static_cast<double>(d.score)},
            {QStringLiteral("x"), d.box.x},
            {QStringLiteral("y"), d.box.y},
            {QStringLiteral("width"), d.box.width},
            {QStringLiteral("height"), d.box.height}
        });
    }
    return QJsonDocument(QJsonObject{
        {QStringLiteral("file_name"), result.fileName},
        {QStringLiteral("annotated_image"), imagePath},
        {QStringLiteral("detections"), detections}
    }).toJson(QJsonDocument::Compact);
}

}  // namespace

bool Exporter::save(const ExportOptions& options,
                    const std::vector<ImageExportResult>& results,
                    const std::atomic<bool>& running,
                    QString& savedDirectory,
                    QString& errorMsg)
{
    savedDirectory.clear();
    errorMsg.clear();
    if (!running) return false;
    if (results.empty()) {
        errorMsg = QStringLiteral("没有可导出的图片");
        return false;
    }

    // 在目标目录内暂存；全部写完后再重命名，取消或写入失败会清理暂存目录。
    QDir output(options.directory);
    QTemporaryDir staging(output.absoluteFilePath(QStringLiteral(".yolo-export-XXXXXX")));
    if (!staging.isValid()) {
        errorMsg = QStringLiteral("无法在输出目录创建暂存目录：%1").arg(options.directory);
        return false;
    }
    const QDir staged(staging.path());
    if (!staged.mkdir(QStringLiteral("images"))) {
        errorMsg = QStringLiteral("无法创建标注图片目录：%1").arg(options.directory);
        return false;
    }

    const bool csv = options.format == ExportFormat::Csv;
    QFile table(staged.filePath(csv ? QStringLiteral("detections.csv") : QStringLiteral("detections.json")));
    const auto write = [&table, &errorMsg](const QByteArray& data) {
        if (table.write(data) == data.size()) return true;
        errorMsg = QStringLiteral("无法写入检测结果文件：%1").arg(table.errorString());
        return false;
    };
    if (!table.open(QIODevice::WriteOnly)) {
        errorMsg = QStringLiteral("无法创建检测结果文件：%1").arg(table.errorString());
        return false;
    }
    // CSV 使用 UTF-8 BOM，便于 Windows 表格软件识别中文。
    if (!write(csv ? "\xEF\xBB\xBF" "file_name,annotated_image,class_name,class_id,confidence,x,y,width,height\r\n"
                   : "[\n")) return false;

    for (std::size_t i = 0; i < results.size(); ++i) {
        if (!running) return false;
        const auto& result = results[i];
        // 用序号命名，避免同名、不同扩展名或过长文件名发生冲突。
        const QString imagePath = QStringLiteral("images/%1.png").arg(i + 1, 6, 10, QLatin1Char('0'));
        if (!result.annotatedImage.save(staged.filePath(imagePath), "PNG")) {
            errorMsg = QStringLiteral("无法保存标注图片：%1").arg(result.fileName);
            return false;
        }
        if (!csv && i > 0 && !write(",\n")) return false;
        if (!write(csv ? csvRows(result, imagePath) : jsonImage(result, imagePath))) return false;
    }
    if (!csv && !write("\n]\n")) return false;
    if (!table.flush()) {
        errorMsg = QStringLiteral("无法写完检测结果文件：%1").arg(table.errorString());
        return false;
    }
    table.close();
    if (table.error() != QFileDevice::NoError) {
        errorMsg = QStringLiteral("无法关闭检测结果文件：%1").arg(table.errorString());
        return false;
    }

    if (!running) return false;
    const QString finalPath = output.absoluteFilePath(
        QStringLiteral("yolo-%1").arg(QUuid::createUuid().toString(QUuid::WithoutBraces)));
    if (!output.rename(staging.path(), finalPath)) {
        errorMsg = QStringLiteral("无法发布检测结果目录：%1").arg(finalPath);
        return false;
    }
    staging.setAutoRemove(false);
    savedDirectory = QDir::toNativeSeparators(finalPath);
    return true;
}
