#include "classnames.h"

#include <cctype>
#include <fstream>

namespace {

const char* const kCoco80[] = {
    "person", "bicycle", "car", "motorcycle", "airplane", "bus", "train",
    "truck", "boat", "traffic light", "fire hydrant", "stop sign",
    "parking meter", "bench", "bird", "cat", "dog", "horse", "sheep", "cow",
    "elephant", "bear", "zebra", "giraffe", "backpack", "umbrella", "handbag",
    "tie", "suitcase", "frisbee", "skis", "snowboard", "sports ball", "kite",
    "baseball bat", "baseball glove", "skateboard", "surfboard",
    "tennis racket", "bottle", "wine glass", "cup", "fork", "knife", "spoon",
    "bowl", "banana", "apple", "sandwich", "orange", "broccoli", "carrot",
    "hot dog", "pizza", "donut", "cake", "chair", "couch", "potted plant",
    "bed", "dining table", "toilet", "tv", "laptop", "mouse", "remote",
    "keyboard", "cell phone", "microwave", "oven", "toaster", "sink",
    "refrigerator", "book", "clock", "vase", "scissors", "teddy bear",
    "hair drier", "toothbrush",
};

constexpr std::size_t kCoco80Count = sizeof(kCoco80) / sizeof(kCoco80[0]);
static_assert(kCoco80Count == 80, "COCO 80 class table size mismatch");

std::string trimAscii(const std::string& s) {
    std::size_t b = 0;
    std::size_t e = s.size();
    while (b < e && std::isspace((unsigned char)s[b])) ++b;
    while (e > b && std::isspace((unsigned char)s[e - 1])) --e;
    return s.substr(b, e - b);
}

}  // namespace

const std::vector<std::string>& coco80ClassNames() {
    static const std::vector<std::string> names(kCoco80, kCoco80 + kCoco80Count);
    return names;
}

bool loadClassNamesFromFile(const std::string& path,
                            std::size_t expectedCount,
                            std::vector<std::string>& out,
                            std::string* errorMsg) {
    out.clear();

    auto fail = [errorMsg](const std::string& msg) {
        if (errorMsg) *errorMsg = msg;
        return false;
    };

    std::ifstream file(path);
    if (!file.is_open()) {
        return fail("无法打开类别文件: " + path);
    }

    std::string line;
    while (std::getline(file, line)) {
        const std::string name = trimAscii(line);
        if (!name.empty()) out.push_back(name);
    }

    if (out.empty()) {
        return fail("类别文件没有有效内容: " + path);
    }

    if (expectedCount > 0 && out.size() != expectedCount) {
        return fail("类别数不匹配: " + path + " 有 " +
                    std::to_string(out.size()) + " 个名称, 模型期望 " +
                    std::to_string(expectedCount) + " 类");
    }

    return true;
}
