#include "MainWindow.h"
#include <QApplication>
#include <QImageReader>
#include <QMessageBox>
#include <QStandardPaths>

// 应用名决定本地数据目录。数据库和设置均不写入程序安装目录。
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setApplicationName("LunarPhantasm");
    if (!QImageReader(":/assets/backgrounds/menu.jpg").canRead()) {
        QMessageBox::critical(nullptr, "幻月谭", "无法读取背景，请检查 imageformats/qjpeg.dll 是否随程序部署。");
        return 1;
    }
    MainWindow window(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation));
    window.show();
    return app.exec();
}
