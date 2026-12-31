#include <QApplication>
#include <QFile>
#include <QFont>
#include <QStyle>
#include <QStyleFactory>
#include "mainwindow.h"

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    // Fusion 是 QSS 的统一底层样式，避免 Windows 原生主题残留凸起粗边框。
    if (QStyle* fusion = QStyleFactory::create(QStringLiteral("Fusion"))) {
        QApplication::setStyle(fusion);
    }

    // 统一界面字体；字号和字重继续由 QSS 按控件角色覆盖。
    QFont uiFont;
    uiFont.setFamilies({QStringLiteral("Microsoft YaHei UI"), QStringLiteral("Segoe UI")});
    uiFont.setStyleHint(QFont::SansSerif);
    uiFont.setPixelSize(13);
    app.setFont(uiFont);

    // QSS 编译进可执行文件，不依赖运行目录，也不访问网络。
    QFile styleFile(QStringLiteral(":/app.qss"));
    if (styleFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        app.setStyleSheet(QString::fromUtf8(styleFile.readAll()));
    }

    MainWindow w;
    w.show();

    return app.exec();
}
