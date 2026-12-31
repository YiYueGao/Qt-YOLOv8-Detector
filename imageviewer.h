#pragma once
#ifndef IMAGEVIEWER_H
#define IMAGEVIEWER_H

#include <QImage>
#include <QWidget>

// ImageViewer：只读图像画布。
// 控件本身不做推理、不保存缩放缓存，也不复制像素；全部绘制都在 paintEvent 中
// 按当前控件尺寸即时完成。上游仍通过信号把已深拷贝的 QImage 交给显示层。
class ImageViewer : public QWidget {
    Q_OBJECT

public:
    // parent 为空时作为独立顶层控件；否则尺寸交给父布局管理。
    explicit ImageViewer(QWidget* parent = nullptr);

    // 保存传入图像（QImage 隐式共享，这里不额外 copy）并请求重绘。
    void setImage(const QImage& image);

    // 清空当前图像并请求重绘，恢复居中占位文案。
    void clearImage();

    // 是否存在可显示的图像（以 QImage::isNull 为准）。
    bool hasImage() const;

    // 返回当前图像；const 引用避免调用方无意中触发拷贝。
    // 若需把图像带到其它线程使用，调用方应自行 copy()。
    const QImage& image() const;

    // 建议最小尺寸与首选尺寸，供父布局在空间紧张时参考。
    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

protected:
    // 全部绘制集中在这里：圆角深色画布、等比居中图像、尺寸胶囊或占位文案。
    void paintEvent(QPaintEvent* event) override;

private:
    // 当前展示的图像；空图表示显示占位文案。
    QImage m_image;
};

#endif // IMAGEVIEWER_H
