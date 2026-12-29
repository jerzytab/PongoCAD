// Linetypes and hatch patterns loaded from .lin and .pat files.

#include <pongocad/core/geometry/Hatch.hpp>
#include <pongocad/io/native/NativeSerializer.hpp>
#include <pongocad/ui/CanvasWidget.hpp>
#include <pongocad/ui/HatchDialog.hpp>
#include <pongocad/ui/LinetypeDialog.hpp>
#include <pongocad/ui/MainWindow.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QTreeWidget>

#include <filesystem>
#include <functional>

using namespace pongocad;
namespace geo = pongocad::core::geometry;

namespace {

/// Own file windows, which a test can answer, and no patterns kept from before.
class Clean {
public:
    Clean() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, true);
        clear();
    }
    ~Clean() {
        QApplication::setAttribute(Qt::AA_DontUseNativeDialogs, false);
        clear();
    }
    Clean(const Clean&) = delete;
    Clean& operator=(const Clean&) = delete;

private:
    static void clear() {
        QFile::remove(QStandardPaths::writableLocation(QStandardPaths::AppLocalDataLocation) + QStringLiteral("/patterns.pat"));
        QSettings{}.remove(QStringLiteral("files/patternFolder"));
        geo::setOwnHatchPatterns({});
    }
};

QString written(const QTemporaryDir& folder, const QString& name, const QByteArray& text) {
    const QString path = QDir{folder.path()}.filePath(name);
    QFile file{path};
    REQUIRE(file.open(QIODevice::WriteOnly));
    file.write(text);
    return path;
}

void run(ui::MainWindow& window, const char* command) {
    QMetaObject::invokeMethod(&window, "onCommandSubmitted", Qt::DirectConnection, Q_ARG(QString, QString::fromLatin1(command)));
}

/// Answers the window that opens next.
void whenOpen(const std::function<void(QDialog&)>& answer) {
    QTimer::singleShot(0, qApp, [answer] {
        auto* dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
        REQUIRE(dialog != nullptr);
        answer(*dialog);
    });
}

/// Chooses the file, then answers what is asked about its content.
void chooseFile(QDialog& dialog, const QString& path, const std::function<void(QDialog&)>& then) {
    auto* files = qobject_cast<QFileDialog*>(&dialog);
    REQUIRE(files != nullptr);
    files->setDirectory(QFileInfo{path}.absolutePath());
    files->findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))->setText(path);
    whenOpen(then);
    dialog.accept();
}

} // namespace

TEST_CASE("Linetypes from a file go into the drawing", "[ui][patterns]") {
    const Clean clean;
    const QTemporaryDir folder;
    // acad.lin is in inches; the description is in the UTF-8.
    const auto path = written(folder, QStringLiteral("acad.lin"), "*FENCE,Fence --x--\nA,1,-.5,[\"x\",STANDARD,S=.1,X=-.3,Y=-.05],-.5\n*WALL,Wall\nA,2,-1\n");
    ui::MainWindow window;
    run(window, "_NEW");
    QString chosen;
    whenOpen([&](QDialog& dialog) {
        whenOpen([&](QDialog& files) {
            chooseFile(files, path, [&](QDialog& chooser) {
                auto* list = chooser.findChild<QTreeWidget*>(QStringLiteral("patternList"));
                REQUIRE(list != nullptr);
                CHECK(list->topLevelItemCount() == 2);
                CHECK(list->selectedItems().empty());
                CHECK(chooser.findChild<QComboBox*>(QStringLiteral("patternUnits"))->currentIndex() == 1);
                chooser.findChild<QLineEdit*>(QStringLiteral("patternSearch"))->setText(QStringLiteral("fen"));
                chooser.findChild<QPushButton*>(QStringLiteral("patternAll"))->click();
                chooser.accept();
            });
        });
        dialog.findChild<QPushButton*>(QStringLiteral("linetypeLoad"))->click();
        const auto* table = dialog.findChild<QTableWidget*>(QStringLiteral("linetypeTable"));
        chosen = table->item(table->currentRow(), 0)->text();
        dialog.reject(); // what was loaded stays, as in AutoCAD
    });
    run(window, "_LINETYPE");
    CHECK(chosen == QStringLiteral("FENCE"));

    const QString saved = QDir{folder.path()}.filePath(QStringLiteral("fence.pongo"));
    whenOpen([&](QDialog& files) {
        files.findChild<QLineEdit*>(QStringLiteral("fileNameEdit"))->setText(saved);
        files.accept();
    });
    run(window, "_SAVEAS");
    const auto document = io::native::loadFile(std::filesystem::path{saved.toStdU16String()});
    REQUIRE(document);
    CHECK(document->findLinetypeByName("WALL") == nullptr); // was not chosen
    const auto* fence = document->findLinetypeByName("FENCE");
    REQUIRE(fence != nullptr);
    CHECK(fence->pattern.dashes == std::vector<double>{25.4, -12.7, -12.7});
    REQUIRE(fence->pattern.marks.size() == 1);
    CHECK(fence->pattern.marks[0].text == "x");
}

TEST_CASE("Hatch patterns from a file stay with the program", "[ui][patterns][hatch]") {
    const Clean clean;
    const QTemporaryDir folder;
    const auto path = written(
        folder, QStringLiteral("mine.pat"), "*WAVES, Waves\n0, 0,0, 0,4, 2,-1\n*HUGE, Huge\n0, 0,0, 0,900\n*ansi31, Mine\n30, 0,0, 0,5\n"
    );
    const auto standard = geo::hatchPatterns().size();
    {
        ui::MainWindow window;
        run(window, "_NEW");
        whenOpen([&](QDialog& dialog) {
            auto* list = dialog.findChild<QListWidget*>(QStringLiteral("hatchPatterns"));
            auto* remove = dialog.findChild<QPushButton*>(QStringLiteral("hatchRemove"));
            CHECK_FALSE(remove->isEnabled());
            whenOpen([&](QDialog& files) {
                chooseFile(files, path, [&](QDialog& chooser) {
                    CHECK(chooser.findChild<QComboBox*>(QStringLiteral("patternUnits"))->currentIndex() == 0);
                    chooser.findChild<QPushButton*>(QStringLiteral("patternAll"))->click();
                    chooser.accept();
                });
            });
            dialog.findChild<QPushButton*>(QStringLiteral("hatchLoad"))->click();
            CHECK(list->count() == static_cast<int>(standard) + 2);
            CHECK(list->currentItem()->data(Qt::UserRole).toString() == QStringLiteral("WAVES"));
            CHECK(remove->isEnabled());
            dialog.accept();
        });
        run(window, "_HATCH");
        CHECK(window.findChild<ui::CanvasWidget*>()->toolSettings().hatchPattern == "WAVES");
    }
    geo::setOwnHatchPatterns({});
    CHECK(geo::findHatchPattern("WAVES") == nullptr);

    ui::MainWindow window; // the next start
    run(window, "_NEW");
    REQUIRE(geo::findHatchPattern("waves") != nullptr);
    CHECK(geo::findHatchPattern("ANSI31")->description == "Mine");
    CHECK(geo::isStandardHatchPattern("ANSI31"));
    CHECK_FALSE(geo::isStandardHatchPattern("WAVES"));

    // Something can be seen of the largest ones too.
    const QImage swatch = ui::hatchSwatch(*geo::findHatchPattern("HUGE"), QSize{84, 44}, 1.0, Qt::white).toImage();
    bool drawn = false;
    for (int y = 0; y < swatch.height(); ++y) {
        drawn = drawn || swatch.pixelColor(40, y).alpha() > 0;
    }
    CHECK(drawn);

    whenOpen([&](QDialog& dialog) {
        auto* list = dialog.findChild<QListWidget*>(QStringLiteral("hatchPatterns"));
        list->setCurrentRow(0); // ANSI31, replaced
        dialog.findChild<QPushButton*>(QStringLiteral("hatchRemove"))->click();
        CHECK(list->count() == static_cast<int>(standard) + 2);
        dialog.reject();
    });
    run(window, "_HATCH");
    CHECK(geo::findHatchPattern("ANSI31")->description != "Mine"); // the one of the program is back
    CHECK(geo::ownHatchPatterns().size() == 2);
}
