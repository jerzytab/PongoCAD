// Developer tool: saves screenshots of the UI for visual review.
//   opencad2d_ui_snapshot <output-dir>
// Writes main_window.png and icons.png (every CadIconId at 16, 20 and 32 px).

#include <opencad2d/ui/CadIcons.hpp>
#include <opencad2d/ui/MainWindow.hpp>
#include <opencad2d/ui/Theme.hpp>

#include <QApplication>
#include <QDir>
#include <QFont>
#include <QPainter>
#include <QPixmap>
#include <QThread>
#include <QTimer>

#include <array>
#include <cstdio>

namespace {

using opencad2d::ui::CadIconId;
using opencad2d::ui::CadIcons;

void settle() {
    for (int i = 0; i < 20; ++i) {
        QApplication::processEvents();
        QThread::msleep(15);
    }
}

QPixmap iconSheet() {
    constexpr int kCount = static_cast<int>(CadIconId::ModExplode) + 1;
    constexpr int kColumns = 16;
    constexpr std::array<int, 3> kSizes{16, 20, 32};
    constexpr int kCell = 44;
    const int rows = (kCount + kColumns - 1) / kColumns;
    const int blockWidth = kColumns * kCell;

    QPixmap sheet{blockWidth * static_cast<int>(kSizes.size()) + 20, rows * kCell + 30};
    sheet.fill(QColor{0x2b, 0x2d, 0x30});
    QPainter p{&sheet};
    p.setPen(QColor{0x86, 0x8a, 0x91});
    QFont font = p.font();
    font.setPixelSize(9);
    p.setFont(font);

    for (std::size_t s = 0; s < kSizes.size(); ++s) {
        const int size = kSizes[s];
        const int x0 = static_cast<int>(s) * (blockWidth + 10);
        p.drawText(x0 + 4, 16, QStringLiteral("%1 px").arg(size));
        for (int i = 0; i < kCount; ++i) {
            const int cx = x0 + (i % kColumns) * kCell;
            const int cy = 24 + (i / kColumns) * kCell;
            const QPixmap icon = CadIcons::icon(static_cast<CadIconId>(i), size).pixmap(size, size);
            p.drawPixmap(cx + (kCell - size) / 2, cy + (kCell - 10 - size) / 2, icon);
            p.drawText(QRect{cx, cy + kCell - 12, kCell, 10}, Qt::AlignCenter, QString::number(i));
        }
    }
    return sheet;
}

} // namespace

int main(int argc, char* argv[]) {
    QApplication app{argc, argv};
    opencad2d::ui::Theme::apply(app);
    const QDir out{argc > 1 ? QString::fromLocal8Bit(argv[1]) : QStringLiteral(".")};
    QDir{}.mkpath(out.absolutePath());

    opencad2d::ui::MainWindow window;
    window.resize(1600, 960);
    window.show();
    settle();
    const bool okWindow = window.grab().save(out.filePath(QStringLiteral("main_window.png")));
    const bool okIcons = iconSheet().save(out.filePath(QStringLiteral("icons.png")));

    std::printf("main_window.png: %s\nicons.png: %s\n", okWindow ? "ok" : "FAILED", okIcons ? "ok" : "FAILED");
    return okWindow && okIcons ? 0 : 1;
}
