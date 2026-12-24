// The Dimension menu.

#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QTemporaryDir>

using namespace microcad::ui;

namespace {

/// Below `menu`; the entries that cannot be used, without ampersands.
QStringList greyed(const QMenu& menu) {
    QStringList out;
    for (const auto* action : menu.actions()) {
        if (action->menu() != nullptr) {
            out += greyed(*action->menu());
        } else if (!action->isSeparator() && !action->isEnabled()) {
            out << action->text();
        }
    }
    return out;
}

} // namespace

TEST_CASE("Nothing is greyed out in the Dimension menu", "[ui][dimension][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("dimensions.mcad"));
    REQUIRE(microcad::io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    CHECK(greyed(*window.findChild<QMenuBar*>()->actions()[7]->menu()).isEmpty());
}
