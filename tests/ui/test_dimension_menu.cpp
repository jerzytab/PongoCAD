// The Dimension menu.

#include <microcad/io/native/NativeSerializer.hpp>
#include <microcad/ui/DocumentFile.hpp>
#include <microcad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QAction>
#include <QMenu>
#include <QMenuBar>
#include <QTemporaryDir>

#include <algorithm>

using namespace microcad::ui;

TEST_CASE("The Dimension menu has the new commands", "[ui][dimension][menu]") {
    const QTemporaryDir folder;
    const auto path = folder.filePath(QStringLiteral("dimensions.mcad"));
    REQUIRE(microcad::io::native::saveFile({}, toPath(path)));
    MainWindow window;
    REQUIRE(window.openDrawingFile(path));
    const auto actions = window.findChild<QMenuBar*>()->actions()[7]->menu()->actions();
    const auto usable = std::ranges::count_if(actions, [](const QAction* action) {
        return !action->isSeparator() && action->menu() == nullptr && action->isEnabled();
    });
    CHECK(usable == 15);
}
