#ifndef YOLODETECTOR_H
#define YOLODETECTOR_H

#endif // YOLODETECTOR_H


#pragma once

#include <opencv2/opencv.hpp>
#include <opencv2/dnn.hpp>
#include <string>
#include <vector>

struct Detection {
    cv::Rect box;
    float score = 0.f;
    int classId = -1;
    std::string className;  // 无可用名称时为空，显示端回退 classId
};

struct DetectTiming {
    double preprocessMs = 0.0;
    double inferMs = 0.0;
    double postprocessMs = 0.0;
    double totalMs = 0.0;
};

class YoloDetector {
public:
    bool load(const std::string& modelPath,
              int inputSize = 640,
              float confThreshold = 0.25f,
              float nmsThreshold = 0.45f);

    // 用 classes.txt 覆盖内置 COCO80。打开失败/内容为空返回 false 并写 *errorMsg；
    // 失败时保留原名称（内置 COCO80），检测不受影响。
    // 类别数与模型输出不符在 detect 时告警并回退，不崩溃。
    bool loadClassNames(const std::string& path, std::string* errorMsg = nullptr);
    const std::vector<std::string>& classNames() const { return m_classNames; }

    // 由调用方读取模型字节，避免 ONNX 文件名受 OpenCV 窄字符路径限制。
    bool loadFromBuffer(const char* data, std::size_t size, std::string& errorMsg);

    // 缓存最近一帧的推理输出；重复调整阈值只执行后处理。
    bool infer(const cv::Mat& src, DetectTiming& timing, std::string& errorMsg);
    bool filter(float confThreshold, float nmsThreshold, std::vector<Detection>& result,
                DetectTiming& timing, std::string& errorMsg);

    // 兼容无 Qt 的既有调用，使用 load 时指定的阈值。
    std::vector<Detection> detect(const cv::Mat& src, DetectTiming* timing = nullptr);

private:
    bool finishLoad();
    cv::dnn::Net m_net;
    cv::Mat m_output;
    cv::Size m_sourceSize;
    float m_scale = 1.0f;
    int m_padX = 0;
    int m_padY = 0;
    int m_inputSize = 640;
    float m_confThreshold = 0.25f;
    float m_nmsThreshold = 0.45f;
    bool m_loaded = false;
    std::vector<std::string> m_classNames;  // 默认内置 COCO80
    bool m_classNameMismatchWarned = false;
};