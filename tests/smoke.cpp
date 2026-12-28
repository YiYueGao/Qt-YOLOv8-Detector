// 冒烟测试：不依赖 Qt，直接链接 yolodetector.cpp + classnames.cpp，验证阶段1改动。
// 这是检测回归的正式 harness（不进 qt_add_executable）。
// 编译与运行方法见仓库根目录 HANDOFF.md 第 9 节。
#include "yolodetector.h"
#include "classnames.h"
#include <opencv2/opencv.hpp>
#include <cstdio>
#include <fstream>

int main() {
    const std::string model = "D:/learning/Qt/yolo_widgets/models/yolov8n.onnx";
    const std::string img = "D:/learning/Qt/demo/test.jpg";

    printf("[builtin] coco80 size=%zu, names[16]=%s, names[79]=%s\n",
           coco80ClassNames().size(),
           coco80ClassNames()[16].c_str(),   // dog
           coco80ClassNames()[79].c_str());  // toothbrush

    cv::Mat src = cv::imread(img);
    if (src.empty()) { printf("[FAIL] imread %s\n", img.c_str()); return 1; }

    // 1) 内置 COCO80 检测狗图（回归基线：dog: 0.84, box=(134,92 202x233)）
    {
        YoloDetector det;
        if (!det.load(model)) { printf("[FAIL] load model\n"); return 1; }
        DetectTiming t;
        auto dets = det.detect(src, &t);
        for (const auto& d : dets)
            printf("[detect] %s: %.2f (id=%d) box=(%d,%d %dx%d)\n",
                   d.className.c_str(), d.score, d.classId,
                   d.box.x, d.box.y, d.box.width, d.box.height);
        printf("[timing] pre=%.1fms infer=%.1fms post=%.1fms total=%.1fms\n",
               t.preprocessMs, t.inferMs, t.postprocessMs, t.totalMs);
    }

    // 使用改动前的十六进制浮点输出做位级比较，并检查缓存可逆筛选。
    {
        YoloDetector det;
        DetectTiming timing;
        std::string errorMsg;
        std::vector<Detection> result;
        if (!det.load(model) || !det.infer(src, timing, errorMsg) ||
            !det.filter(1.0f, 0.45f, result, timing, errorMsg) || !result.empty() ||
            !det.filter(0.25f, 0.45f, result, timing, errorMsg) || result.size() != 1) {
            printf("[FAIL] cached threshold filtering: %s\n", errorMsg.c_str());
            return 1;
        }
        const auto& dog = result.front();
        if (dog.classId != 16 || dog.className != "dog" || dog.box != cv::Rect(134, 92, 202, 233) ||
            dog.score != 0x1.aead06p-1f) {
            printf("[FAIL] default detection differs from baseline: score=%a\n", dog.score);
            return 1;
        }
        // 同一帧关闭抑制后，应能保留默认 NMS 去掉的重叠框。
        if (!det.filter(0.25f, 1.0f, result, timing, errorMsg) || result.size() <= 1) {
            printf("[FAIL] cached NMS threshold filtering: %s\n", errorMsg.c_str());
            return 1;
        }
        printf("[cached] bit-exact dog score; confidence and NMS passed\n");
    }

    // 2) classes.txt 缺失 -> 明确错误，不崩溃
    {
        std::string err;
        YoloDetector det; det.load(model);
        bool ok = det.loadClassNames("D:/no_such_dir/classes.txt", &err);
        printf("[expect 0] missing file -> ok=%d err=%s\n", (int)ok, err.c_str());
    }

    // 3) 类别数不匹配（5 行）-> 加载成功，detect 告警一次并回退 classId
    {
        {
            std::ofstream f("_mismatch_classes.txt");  // 嵌套作用域：先关闭文件再读
            f << "aaa\nbbb\nccc\nddd\neee\n";
        }
        YoloDetector det; det.load(model);
        bool ok = det.loadClassNames("_mismatch_classes.txt", nullptr);
        printf("[expect 1] mismatch-count load -> ok=%d size=%zu\n",
               (int)ok, det.classNames().size());
        auto dets = det.detect(src, nullptr);
        for (const auto& d : dets)
            printf("[fallback] className='%s' id=%d score=%.2f\n",
                   d.className.c_str(), d.classId, d.score);
    }

    // 4) 正确 80 行 classes.txt -> 名称生效
    {
        {
            std::ofstream f("_ok_classes.txt");
            for (const auto& n : coco80ClassNames()) f << n << "\n";
        }
        YoloDetector det; det.load(model);
        bool ok = det.loadClassNames("_ok_classes.txt", nullptr);
        printf("[expect 1] 80-line load -> ok=%d size=%zu\n",
               (int)ok, det.classNames().size());
        auto dets = det.detect(src, nullptr);
        for (const auto& d : dets)
            printf("[file-detect] %s: %.2f\n", d.className.c_str(), d.score);
    }

    // 5) 稳定性：连续 10 帧平均 infer 耗时
    {
        YoloDetector det; det.load(model);
        det.detect(src, nullptr);  // warmup
        double s = 0;
        for (int i = 0; i < 10; ++i) {
            DetectTiming tt;
            det.detect(src, &tt);
            s += tt.inferMs;
        }
        printf("[timing] avg infer over 10 frames = %.1fms\n", s / 10);
    }

    printf("DONE\n");
    return 0;
}
