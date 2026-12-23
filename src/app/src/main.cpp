#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/ProgramSettings.hpp>
#include <microcad/ui/Theme.hpp>

#include <QApplication>
#include <QIcon>
#include <QStringList>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationVersion(QStringLiteral(MICROCAD_VERSION));

    QApplication::setWindowIcon(microcad::ui::CadIcons::icon(microcad::ui::CadIconId::AppLogoA));

    microcad::ui::Theme::apply(app);
    microcad::core::text::setLanguage(microcad::ui::ProgramSettings::load().language);

    microcad::ui::MainWindow window;
    window.show();

    // After the window is on screen, so dialogs have a parent to sit on.
    const QStringList arguments = QApplication::arguments();
    QTimer::singleShot(0, &window, [&window, arguments] {
        if (arguments.size() > 1) {
            // "MicroCAD.exe rysunek.dxf", also used by "Open with".
            for (const QString& path : arguments.mid(1)) {
                window.openDrawingFile(path);
            }
        } else {
            window.offerAutosaveRecovery();
        }
    });

    return QApplication::exec();
}
