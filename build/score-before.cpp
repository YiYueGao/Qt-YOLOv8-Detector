#include <opencv2/opencv.hpp>
#include <cstdio>
#include <string>
#include <vector>
// 与改动前的目标文件使用同一类布局，仅用于一次性基线对照。
struct Detection { cv::Rect box; float score = 0.f; int classId = -1; std::string className; };
struct DetectTiming { double preprocessMs=0, inferMs=0, postprocessMs=0, totalMs=0; };
class YoloDetector {
public:
    bool load(const std::string&, int=640, float=.25f, float=.45f);
    std::vector<Detection> detect(const cv::Mat&, DetectTiming* = nullptr);
private:
    cv::dnn::Net m_net;
    int m_inputSize = 640;
    float m_confThreshold = 0.25f;
    float m_nmsThreshold = 0.45f;
    bool m_loaded = false;
    std::vector<std::string> m_classNames;
    bool m_classNameMismatchWarned = false;
};
int main() {
    YoloDetector det;
    if (!det.load("models/yolov8n.onnx")) return 1;
    for (const auto& d : det.detect(cv::imread("D:/learning/Qt/demo/test.jpg")))
        std::printf("%s %a %d %d %d %d %d\n", d.className.c_str(), d.score, d.classId, d.box.x, d.box.y, d.box.width, d.box.height);
}
