#ifndef CLASSNAMES_H
#define CLASSNAMES_H

#pragma once

#include <cstddef>
#include <string>
#include <vector>

// 内置 COCO 80 类名称，顺序与 models/yolov8n.onnx 的类别输出通道一致。
// 返回内部静态表，调用方不要修改其内容。
const std::vector<std::string>& coco80ClassNames();

// 从 classes.txt 加载类别名称，每行一个：
//  - 忽略空行与行尾 \r（兼容 Windows/Linux 换行）；
//  - expectedCount > 0 时校验行数，不一致返回 false 并写 *errorMsg；
//  - 打开失败 / 内容为空返回 false；不抛异常、不崩溃。
bool loadClassNamesFromFile(const std::string& path,
                            std::size_t expectedCount,
                            std::vector<std::string>& out,
                            std::string* errorMsg = nullptr);

#endif // CLASSNAMES_H
