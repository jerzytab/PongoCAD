#include <opencad2d/ui/MainWindow.hpp>
#include <opencad2d/ui/Theme.hpp>

#include <QApplication>
#include <QStringList>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    opencad2d::ui::Theme::apply(app);

    opencad2d::ui::MainWindow window;
    window.show();

    // After the window is on screen, so dialogs have a parent to sit on.
    const QStringList arguments = QApplication::arguments();
    QTimer::singleShot(0, &window, [&window, arguments] {
        if (arguments.size() > 1) {
            // "MicroCAD.exe rysunek.dxf", also used by "Open with".
            window.openDrawingFile(arguments.at(1));
        } else {
            window.offerAutosaveRecovery();
        }
    });

    return QApplication::exec();
}
