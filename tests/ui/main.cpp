// UI tests need a QApplication (widgets, fonts, pixmaps).

#include <catch2/catch_session.hpp>

#include <QApplication>
#include <QtGlobal>

int main(int argc, char* argv[]) {
#ifdef Q_OS_LINUX
    // Headless CI: render without a display server.
    if (qEnvironmentVariableIsEmpty("DISPLAY") && qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
        qputenv("QT_QPA_PLATFORM", "offscreen");
    }
#endif
    QApplication app{argc, argv};
    return Catch::Session().run(argc, argv);
}
