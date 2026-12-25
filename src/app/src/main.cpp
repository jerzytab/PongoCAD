#include <microcad/ui/CadIcons.hpp>
#include <microcad/ui/MainWindow.hpp>
#include <microcad/ui/ProgramSettings.hpp>
#include <microcad/ui/Theme.hpp>

#include <QApplication>
#include <QLocale>
#include <QIcon>
#include <QStringList>
#include <QTimer>

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    QApplication::setOrganizationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationName(QStringLiteral("MicroCAD"));
    QApplication::setApplicationVersion(QStringLiteral(MICROCAD_VERSION));

    QApplication::setWindowIcon(microcad::ui::CadIcons::icon(microcad::ui::CadIconId::AppLogoA));

    const auto settings = microcad::ui::ProgramSettings::load();
    microcad::ui::Theme::apply(app, settings.look);
    microcad::core::text::setLanguage(settings.language);
    if (microcad::core::text::language() == microcad::core::text::Language::English) {
        QLocale::setDefault(QLocale{QLocale::English, QLocale::UnitedKingdom}); // 2.5, not 2,5
    }

    microcad::ui::MainWindow window;
    window.restoreArrangement();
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
