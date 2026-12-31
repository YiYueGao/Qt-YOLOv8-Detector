#include "yolodetector.h"
#include "classnames.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <iostream>

static double msBetween(std::chrono::steady_clock::time_point a,
                        std::chrono::steady_clock::time_point b) {
    return std::chrono::duration<double, std::milli>(b - a).count();
}

struct LetterboxInfo {
    float scale = 1.0f;
    int pad_x = 0;
    int pad_y = 0;
};

static cv::Mat letterbox(const cv::Mat& src, int targetSize, LetterboxInfo& info) {
    const int w = src.cols;
    const int h = src.rows;
    const float r = std::min((float)targetSize / w, (float)targetSize / h);

    const int newW = (int)std::round(w * r);
    const int newH = (int)std::round(h * r);
    const int padX = (targetSize - newW) / 2;
    const int padY = (targetSize - newH) / 2;

    cv::Mat resized;
    cv::resize(src, resized, cv::Size(newW, newH), 0, 0, cv::INTER_LINEAR);

    cv::Mat canvas(targetSize, targetSize, CV_8UC3, cv::Scalar(114, 114, 114));
    resized.copyTo(canvas(cv::Rect(padX, padY, newW, newH)));

    info.scale = r;
    info.pad_x = padX;
    info.pad_y = padY;
    return canvas;
}

bool YoloDetector::load(const std::string& modelPath,
                        int inputSize,
                        float confThreshold,
                        float nmsThreshold) {
    m_inputSize = inputSize;
    m_confThreshold = confThreshold;
    m_nmsThreshold = nmsThreshold;

    try {
        m_net = cv::dnn::readNetFromONNX(modelPath);
    } catch (const cv::Exception&) {
        m_loaded = false;
        return false;
    }

    return finishLoad();
}

bool YoloDetector::loadFromBuffer(const char* data, std::size_t size, std::string& errorMsg)
{
    // GUI 从 QFile 读取字节，OpenCV 不再负责解析模型路径。
    m_loaded = false;
    if (!data || size == 0) {
        errorMsg = "模型文件为空";
        return false;
    }
    try {
        m_net = cv::dnn::readNetFromONNX(data, size);
        if (finishLoad()) return true;
    } catch (const cv::Exception& e) {
        std::cerr << "[YoloDetector] " << e.what() << std::endl;
    }
    errorMsg = "无法解析 ONNX 模型，请选择有效的 YOLO12 检测模型";
    return false;
}

bool YoloDetector::finishLoad()
{
    // 换模型后作废上一帧输出和类别告警状态。
    m_output.release();
    m_loaded = !m_net.empty();
    if (m_loaded) {
        m_classNames = coco80ClassNames();  // 默认内置 COCO80，可被 loadClassNames 覆盖
        m_classNameMismatchWarned = false;
    }
    return m_loaded;
}

bool YoloDetector::loadClassNames(const std::string& path, std::string* errorMsg) {
    std::vector<std::string> names;
    // expectedCount 传 0：此处还不知道模型类别数，数量校验在 detect 时做
    if (!loadClassNamesFromFile(path, 0, names, errorMsg)) {
        return false;  // 保留原有名称，检测继续可用
    }
    m_classNames = std::move(names);
    m_classNameMismatchWarned = false;
    return true;
}

std::vector<Detection> YoloDetector::detect(const cv::Mat& src, DetectTiming* timing)
{
    // 旧接口仍走同一套处理路径，默认阈值和旧调用保持不变。
    DetectTiming measured;
    std::vector<Detection> result;
    std::string errorMsg;
    if (infer(src, measured, errorMsg)) {
        filter(m_confThreshold, m_nmsThreshold, result, measured, errorMsg);
    }
    if (timing) *timing = measured;
    return result;
}

bool YoloDetector::infer(const cv::Mat& src, DetectTiming& timing, std::string& errorMsg)
try {
    using Clock = std::chrono::steady_clock;
    const auto tStart = Clock::now();
    timing = {};
    errorMsg.clear();
    m_output.release();
    if (!m_loaded || src.empty()) {
        errorMsg = "模型未加载或输入画面为空";
        return false;
    }

    LetterboxInfo info;
    cv::Mat padded = letterbox(src, m_inputSize, info);

    cv::Mat blob = cv::dnn::blobFromImage(
        padded,
        1.0 / 255.0,
        cv::Size(m_inputSize, m_inputSize),
        cv::Scalar(),
        true,
        false
        );

    m_net.setInput(blob);
    const auto tPre = Clock::now();

    std::vector<cv::Mat> outputs;
    m_net.forward(outputs, m_net.getUnconnectedOutLayersNames());
    const auto tInfer = Clock::now();
    timing.preprocessMs = msBetween(tStart, tPre);
    timing.inferMs = msBetween(tPre, tInfer);
    timing.totalMs = msBetween(tStart, tInfer);

    // 拒绝空输出及不兼容的模型，避免把不支持的输出误当成零个检测框。
    if (outputs.empty() || outputs[0].empty() || outputs[0].dims != 3 ||
        outputs[0].size[0] != 1 || outputs[0].size[1] <= 4 || outputs[0].type() != CV_32F) {
        errorMsg = "模型输出不受支持，请使用输出为 [1, 4 + 类别数, 候选框数] 的 YOLOv8 检测模型";
        return false;
    }
    // 下次 forward 前会释放缓存；暂停与预览期间不会调用 forward。
    m_output = outputs[0].isContinuous() ? outputs[0] : outputs[0].clone();
    m_sourceSize = src.size();
    m_scale = info.scale;
    m_padX = info.pad_x;
    m_padY = info.pad_y;
    return true;
} catch (const cv::Exception& e) {
    std::cerr << "[YoloDetector] " << e.what() << std::endl;
    errorMsg = "模型推理失败，请检查所选模型是否兼容 640×640 的 YOLOv8 检测输入";
    return false;
}

bool YoloDetector::filter(float confThreshold, float nmsThreshold, std::vector<Detection>& result,
                          DetectTiming& timing, std::string& errorMsg)
try {
    // 直接从未过滤的输出重算，降低阈值也能恢复上次被排除的框。
    const auto start = std::chrono::steady_clock::now();
    result.clear();
    errorMsg.clear();
    if (!m_loaded || m_output.empty()) {
        errorMsg = "没有可用于阈值筛选的推理结果";
        return false;
    }
    const cv::Mat& out = m_output;

    const int rows = out.size[1];  // COCO 模型为 84
    const int cols = out.size[2];  // 8400
    cv::Mat det = out.reshape(1, rows);  // rows x cols

    const int numClasses = rows - 4;
    // 名称数量必须与模型类别数一致才启用 className，否则告警一次并回退 classId
    const bool useNames = numClasses > 0 && (int)m_classNames.size() == numClasses;
    if (!useNames && numClasses > 0 && !m_classNameMismatchWarned) {
        m_classNameMismatchWarned = true;
        std::cerr << "[YoloDetector] warning: loaded " << m_classNames.size()
                  << " class names but model outputs " << numClasses
                  << " classes, falling back to classId labels" << std::endl;
    }

    std::vector<cv::Rect> boxes;
    std::vector<float> scores;
    std::vector<int> classIds;

    boxes.reserve(cols);
    scores.reserve(cols);
    classIds.reserve(cols);

    for (int c = 0; c < cols; ++c) {
        const float cx = det.at<float>(0, c);
        const float cy = det.at<float>(1, c);
        const float bw = det.at<float>(2, c);
        const float bh = det.at<float>(3, c);

        float bestScore = 0.0f;
        int bestClass = -1;
        for (int r = 4; r < rows; ++r) {
            const float s = det.at<float>(r, c);
            if (s > bestScore) {
                bestScore = s;
                bestClass = r - 4;
            }
        }

        if (bestScore < confThreshold) continue;

        const int x = (int)std::round(cx - bw / 2.0f);
        const int y = (int)std::round(cy - bh / 2.0f);
        const int w = (int)std::round(bw);
        const int h = (int)std::round(bh);

        boxes.emplace_back(x, y, w, h);
        scores.push_back(bestScore);
        classIds.push_back(bestClass);
    }

    std::vector<int> indices;
    cv::dnn::NMSBoxes(boxes, scores, confThreshold, nmsThreshold, indices);

    result.reserve(indices.size());
    for (int idx : indices) {
        const cv::Rect& box = boxes[idx];

        // 使用同一帧保存的 letterbox 参数，坐标计算顺序不变。
        float x1 = (box.x - m_padX) / m_scale;
        float y1 = (box.y - m_padY) / m_scale;
        float x2 = (box.x + box.width - m_padX) / m_scale;
        float y2 = (box.y + box.height - m_padY) / m_scale;

        x1 = std::max(0.0f, std::min(x1, (float)m_sourceSize.width - 1));
        y1 = std::max(0.0f, std::min(y1, (float)m_sourceSize.height - 1));
        x2 = std::max(0.0f, std::min(x2, (float)m_sourceSize.width - 1));
        y2 = std::max(0.0f, std::min(y2, (float)m_sourceSize.height - 1));

        cv::Rect origBox(
            (int)std::round(x1),
            (int)std::round(y1),
            (int)std::round(x2 - x1),
            (int)std::round(y2 - y1)
            );

        std::string className;
        const int cls = classIds[idx];
        if (useNames && cls >= 0 && cls < (int)m_classNames.size()) {
            className = m_classNames[cls];
        }

        result.push_back({origBox, scores[idx], cls, std::move(className)});
    }

    // 每次筛选单独计时，实时预览不会重复计入推理时间。
    timing.totalMs -= timing.postprocessMs;
    timing.postprocessMs = msBetween(start, std::chrono::steady_clock::now());
    timing.totalMs += timing.postprocessMs;
    return true;
} catch (const cv::Exception& e) {
    std::cerr << "[YoloDetector] " << e.what() << std::endl;
    result.clear();
    errorMsg = "检测框筛选失败，请检查模型输出格式";
    return false;
}