#include <microcad/ui/AboutDialog.hpp>
#include <microcad/tools/CommandCatalog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QLabel>

TEST_CASE("The About window names the version, the license and the lack of warranty", "[ui][about]") {
    const QString before = QCoreApplication::applicationVersion();
    QCoreApplication::setApplicationVersion(QStringLiteral("7.8.9"));
    const microcad::ui::AboutDialog dialog;
    QCoreApplication::setApplicationVersion(before);
    const auto text = dialog.findChild<QLabel*>(QStringLiteral("aboutText"))->text();
    for (const char* needed : {"7.8.9", "GNU GPL", "GWARANCJI", "libdxfrw", "LGPL"}) {
        INFO(needed);
        CHECK(text.contains(QString::fromUtf8(needed)));
    }
    CHECK(microcad::tools::findCommand(microcad::tools::standardCommands(), "ABOUT") != nullptr);
}
