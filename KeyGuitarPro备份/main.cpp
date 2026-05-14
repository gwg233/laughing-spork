#include "KeyGuitar.h"
#include <QApplication>
#include <QScreen>
#include <QTimer>

int main(int argc, char *argv[])
{
    QApplication a(argc, argv);

    QFont font("Segoe UI", 9);
    a.setFont(font);

    KeyGuitar w;
    LoadingPage loading;

    QObject::connect(&loading, &LoadingPage::loadingFinished, &w, &QWidget::show);
    QObject::connect(&loading, &LoadingPage::loadingFinished, &loading, &QWidget::close);

    QScreen *screen = a.primaryScreen();
    QRect screenGeometry = screen->geometry();
    int x = (screenGeometry.width() - loading.width()) / 2;
    int y = (screenGeometry.height() - loading.height()) / 2;
    loading.move(x, y);
    loading.show();

    QTimer::singleShot(100, &w, [&w, &loading]() {
        w.initMIDI(&loading);
    });

    return a.exec();
}