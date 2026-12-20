#include <opencad2d/ui/MainWindow.hpp>
#include <opencad2d/ui/Theme.hpp>

#include <QApplication>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationVersion(QStringLiteral("0.1.0"));

    opencad2d::ui::Theme::apply(app);

    opencad2d::ui::MainWindow window;
    window.show();

    return QApplication::exec();
}
