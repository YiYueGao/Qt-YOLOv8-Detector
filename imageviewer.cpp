// ImageViewer 实现：自绘深色圆角画布，按 KeepAspectRatio 居中显示图像。
// 不保存任何缩放缓存，不修改传入 QImage；所有布局都在 paintEvent 中按当前控件尺寸即时计算。
#include "imageviewer.h"

#include <QColor>
#include <QFont>
#include <QFontMetricsF>
#include <QPainter>
#include <QPainterPath>
#include <QPaintEvent>
#include <QPen>
#include <QPointF>
#include <QRectF>
#include <QRgb>
#include <QSizeF>
#include <QSizePolicy>
#include <QString>
#include <QTextLayout>
#include <QTextLine>
#include <QTextOption>

namespace {
// 尺寸参数均使用逻辑像素；QPainter 会按 devicePixelRatio 自动映射到设备像素。
constexpr int kCornerRadius = 16;          // 画布圆角 16px
constexpr qreal kContentPadding = 20.0;    // 内容区四周留白，图像与胶囊都不贴圆角边缘
constexpr int kPlaceholderPixelSize = 14;  // 占位文案字号，接近原 QLabel 的 14px
constexpr int kPillPixelSize = 12;         // 尺寸胶囊字号，小号但保持可读
constexpr qreal kPillPaddingX = 10.0;      // 胶囊内文字左右留白
constexpr qreal kPillPaddingY = 5.0;       // 胶囊内文字上下留白

// 配色沿用设计稿：深色画布、灰蓝占位文案、浅色尺寸图注。
constexpr QRgb kCanvasColor = qRgb(0x0B, 0x12, 0x20);          // 画布底色 #0B1220
constexpr QRgb kPlaceholderColor = qRgb(0x64, 0x75, 0x8B);     // 占位文案 #64748B
constexpr QRgb kPillTextColor = qRgb(0xCB, 0xD5, 0xE1);        // 图注文字 #CBD5E1
constexpr QRgb kPillBackgroundColor = qRgb(0x0F, 0x17, 0x2A);  // 胶囊深色底，绘制时再叠加透明度
constexpr int kPillBackgroundAlpha = 186;                      // 约 73% 不透明：透出底下画面，又保证文字对比度
constexpr int kPillBorderAlpha = 48;                           // 极淡描边，让胶囊在亮色图像上也有清晰边界

// 生成圆角矩形路径；半径不超过短边的一半，控件被压到极小时也不会画出畸形圆角。
QPainterPath roundedRectPath(const QRectF& rect, qreal radius)
{
    const qreal effectiveRadius = qMax<qreal>(0.0, qMin(radius, qMin(rect.width(), rect.height()) / 2.0));
    QPainterPath path;
    path.addRoundedRect(rect, effectiveRadius, effectiveRadius);
    return path;
}

// 在限定矩形内居中绘制可换行的占位文案。
// 采用 QTextLayout 手动排版：WrapAtWordBoundaryOrAnywhere 保证窄宽度下也能在任意位置断行，
// 并先量出总行高再做垂直居中；超出内容区的部分由裁剪兜底，不会溢出圆角画布。
void drawPlaceholderText(QPainter& painter, const QRectF& bounds, const QString& text)
{
    QTextLayout layout(text, painter.font());
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    option.setAlignment(Qt::AlignHCenter);
    layout.setTextOption(option);

    // 逐行按内容区宽度折行并累计高度，供垂直居中计算使用。
    qreal totalHeight = 0.0;
    layout.beginLayout();
    for (;;) {
        QTextLine line = layout.createLine();
        if (!line.isValid()) break;
        line.setLineWidth(bounds.width());
        totalHeight += line.height();
    }
    layout.endLayout();

    // 空间足够时垂直居中；高度不足时从顶部开始绘制，让裁剪只吃掉底部溢出的行。
    const qreal top = bounds.top() + qMax<qreal>(0.0, (bounds.height() - totalHeight) / 2.0);

    // 再收一道内容区裁剪，确保极端小尺寸下文字不会越出内边距。
    painter.save();
    painter.setClipRect(bounds, Qt::IntersectClip);
    layout.draw(&painter, QPointF(bounds.left(), top));
    painter.restore();
}

// 在内容区右上角绘制半透明尺寸胶囊（例如 “1920 × 1080”）。
// 胶囊尺寸完全由文字度量决定；若内容区放不下整枚胶囊就整体跳过，避免残缺或溢出的图注。
void drawSizePill(QPainter& painter, const QRectF& contentRect, const QSize& imageSize)
{
    // 只在控件字体基础上覆盖字号与字重，字体族继续跟随全局 QSS（微软雅黑 UI / Segoe UI）。
    QFont pillFont = painter.font();
    pillFont.setPixelSize(kPillPixelSize);
    pillFont.setWeight(QFont::Medium);
    const QFontMetricsF metrics(pillFont);

    // 乘号用 \u00D7 明确书写，避免源码里 x 与 × 混淆；%1/%2 为图像像素宽高。
    const QString text = QStringLiteral("%1 \u00D7 %2").arg(imageSize.width()).arg(imageSize.height());
    const qreal pillWidth = metrics.horizontalAdvance(text) + 2.0 * kPillPaddingX;
    const qreal pillHeight = metrics.height() + 2.0 * kPillPaddingY;

    // 小尺寸兜底：内容区放不下整枚胶囊时不绘制，绝不画到内容区之外。
    if (pillWidth > contentRect.width() || pillHeight > contentRect.height()) return;

    // 胶囊贴内容区右上角摆放：内容区本身已内缩，因此与画布及图像边缘始终保留间距。
    const QRectF pillRect(contentRect.right() - pillWidth, contentRect.top(), pillWidth, pillHeight);
    const QPainterPath pillPath = roundedRectPath(pillRect, pillHeight / 2.0);

    // 半透明底 + 极淡描边：先填底，再描边，最后绘制浅色文字。
    QColor backgroundColor(kPillBackgroundColor);
    backgroundColor.setAlpha(kPillBackgroundAlpha);
    QColor borderColor(kPillTextColor);
    borderColor.setAlpha(kPillBorderAlpha);

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(backgroundColor);
    painter.drawPath(pillPath);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(borderColor, 1.0));
    painter.drawPath(pillPath);
    painter.setFont(pillFont);
    painter.setPen(QColor(kPillTextColor));
    // 文字矩形使用相同的上下左右内边距，使文字在胶囊中水平、垂直都居中。
    const QRectF textRect = pillRect.adjusted(kPillPaddingX, kPillPaddingY, -kPillPaddingX, -kPillPaddingY);
    painter.drawText(textRect, Qt::AlignCenter, text);
    painter.restore();
}
} // namespace

ImageViewer::ImageViewer(QWidget* parent)
    : QWidget(parent)
{
    // 让控件在父布局中吃满剩余空间；最小/首选尺寸由下面的 sizeHint 系接口提供。
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

    // 只负责自绘像素，不开启 WA_TranslucentBackground，也不声明 WA_OpaquePaintEvent：
    // 这样圆角之外的像素保持未绘制，由父级浅色背景自然透出，不会出现黑角。
    // 若声明 WA_OpaquePaintEvent，Qt 会认为整块矩形都被本控件覆盖，圆角外将无人补底。
}

void ImageViewer::setImage(const QImage& image)
{
    // QImage 隐式共享：赋值只增加引用计数、不复制像素；跨线程深拷贝由上游 DetectThread 保证。
    m_image = image;
    update();
}

void ImageViewer::clearImage()
{
    // 置空后 paintEvent 进入占位文案分支；空 QImage 不持有任何图像数据。
    m_image = QImage();
    update();
}

bool ImageViewer::hasImage() const
{
    // 以 isNull 作为唯一判据，与 setImage/clearImage 的存储语义保持一致。
    return !m_image.isNull();
}

const QImage& ImageViewer::image() const
{
    // 返回 const 引用：调用方无需拷贝即可读取当前帧；需要跨线程使用时由调用方自行 copy()。
    return m_image;
}

QSize ImageViewer::minimumSizeHint() const
{
    // 建议最小尺寸：保证占位文案与尺寸胶囊在常规窗口布局中仍有完整展示空间。
    return QSize(480, 320);
}

QSize ImageViewer::sizeHint() const
{
    // 首选 3:2 画布，实际尺寸由 Expanding 策略与父布局决定。
    return QSize(720, 480);
}

void ImageViewer::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event);

    // 抗锯齿用于圆角与胶囊边缘；SmoothPixmapTransform 让缩放后的图像保持平滑，
    // 两者只在本次绘制内生效，不产生任何离屏 QPixmap 缓存。
    QPainter painter(this);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform, true);

    // 深色圆角画布：fillPath 只填充路径内部，圆角外不落笔，由父级背景透出。
    const QPainterPath canvasPath = roundedRectPath(QRectF(rect()), kCornerRadius);
    painter.fillPath(canvasPath, QColor(kCanvasColor));

    // 后续图像、占位文案、尺寸胶囊统一裁剪在圆角路径内，绝不探出圆角。
    painter.save();
    painter.setClipPath(canvasPath);

    // 内容区四周内缩固定留白；控件被压得比留白还小时直接结束，只保留圆角画布。
    const QRectF contentRect = QRectF(rect()).adjusted(
        kContentPadding, kContentPadding, -kContentPadding, -kContentPadding);
    if (contentRect.width() <= 0.0 || contentRect.height() <= 0.0) {
        painter.restore();
        return;
    }

    // 空图（含宽高为 0 的退化图）都按无图处理，避免下面的比例计算除零。
    if (m_image.isNull() || m_image.width() <= 0 || m_image.height() <= 0) {
        // 占位文案：保持控件字体族，只覆盖字号与颜色。
        QFont placeholderFont = font();
        placeholderFont.setPixelSize(kPlaceholderPixelSize);
        painter.setFont(placeholderFont);
        painter.setPen(QColor(kPlaceholderColor));
        drawPlaceholderText(painter, contentRect,
                            QStringLiteral("选择图片 / 文件夹 / 视频 / 摄像头开始检测"));
    } else {
        // 等比缩放：取宽、高两个方向的较小比例，画面只会完整缩小或放大，绝不拉伸变形。
        const qreal imageWidth = static_cast<qreal>(m_image.width());
        const qreal imageHeight = static_cast<qreal>(m_image.height());
        const qreal scale = qMin(contentRect.width() / imageWidth, contentRect.height() / imageHeight);
        const QSizeF drawSize(imageWidth * scale, imageHeight * scale);

        // 以内容区中心为基准计算目标矩形左上角，实现水平与垂直双向居中。
        const QPointF topLeft(contentRect.center().x() - drawSize.width() / 2.0,
                              contentRect.center().y() - drawSize.height() / 2.0);
        const QRectF targetRect(topLeft, drawSize);

        // 直接把 QImage 绘制到逻辑目标矩形：QPainter 按 devicePixelRatio 映射到设备像素，
        // 不在这里调用 QImage::scaled()，避免每帧分配像素缓冲；图像自带 alpha 时照常混合。
        painter.drawImage(targetRect, m_image);

        // 有图时在内容区右上角叠加尺寸胶囊；使用图像像素宽高。
        drawSizePill(painter, contentRect, m_image.size());
    }

    // 恢复裁剪等状态，保持画笔环境干净。
    painter.restore();
}
