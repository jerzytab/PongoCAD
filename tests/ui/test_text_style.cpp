#include <pongocad/core/commands/Command.hpp>
#include <pongocad/core/geometry/Tolerance.hpp>
#include <pongocad/ui/DimensionStyleDialog.hpp>
#include <pongocad/ui/GlyphPainter.hpp>
#include <pongocad/ui/MainWindow.hpp>
#include <pongocad/ui/TextStyleDialog.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QImage>
#include <QPainter>
#include <QString>

namespace geo = pongocad::core::geometry;
using geo::isClose;
using pongocad::core::model::Document;
using pongocad::ui::TextStyleDialog;

namespace {

/// The dark area of `text` drawn at 1 px per unit, y = 100 at the baseline.
QRect inkOf(const geo::Text& text) {
    QImage image{400, 150, QImage::Format_RGB32};
    image.fill(Qt::white);
    {
        QPainter painter{&image};
        painter.setPen(Qt::black);
        pongocad::ui::GlyphPainter{}.draw(painter, text, 1.0, [](const geo::Vec2& p) {
            return QPointF{p.x + 50.0, 100.0 - p.y};
        });
    }
    QRect ink;
    for (int y = 0; y < image.height(); ++y) {
        for (int x = 0; x < image.width(); ++x) {
            if (qGray(image.pixel(x, y)) < 128) {
                ink |= QRect{x, y, 1, 1};
            }
        }
    }
    return ink;
}

} // namespace

TEST_CASE("Text style command is available and its list lives", "[ui][text]") {
    const pongocad::ui::MainWindow window;
    for (const char* name : {"STYL", "ST", "STYLE"}) {
        INFO(name);
        CHECK(window.isCommandAvailable(QString::fromUtf8(name)));
    }
}

TEST_CASE("Text style dialog edits only what the user touched", "[ui][text]") {
    Document doc;
    auto table = doc.textStyles();
    table.styles[0].widthFactor = 0.123456789; // finer than the box shows
    table.styles[0].font = "Czcionka, której nie ma";
    doc.setTextStyles(table);

    TextStyleDialog dialog{doc};
    CHECK(dialog.styles() == doc.textStyles());
    dialog.findChild<QDoubleSpinBox*>(QStringLiteral("oblique"))->setValue(15.0);
    CHECK(isClose(dialog.styles().styles[0].oblique.degrees(), 15.0));
    CHECK(isClose(dialog.styles().styles[0].widthFactor, 0.123456789));
    CHECK(dialog.styles().styles[0].font == "Czcionka, której nie ma");

    CHECK_FALSE(dialog.addStyle(QStringLiteral("STANDARD")));
    REQUIRE(dialog.addStyle(QStringLiteral("Opis")));
    auto* fonts = dialog.findChild<QComboBox*>(QStringLiteral("font"));
    REQUIRE(fonts->count() > 0);
    const auto installed = fonts->itemText(0);
    fonts->setCurrentText(installed);
    CHECK(dialog.styles().current == 1);
    CHECK(dialog.styles().styles[1].font == installed.toStdString());
    CHECK(dialog.styles().styles[0].font == "Czcionka, której nie ma");
}

TEST_CASE("Dimension style picks its text style", "[ui][text][dimension]") {
    Document doc;
    auto table = doc.textStyles();
    table.styles.push_back({"Opis", "ISOCPEUR", 0.0, 1.0, {}});
    doc.setTextStyles(table);
    pongocad::ui::DimensionStyleDialog dialog{doc};
    CHECK(dialog.styles() == doc.dimensionStyles());
    dialog.findChild<QComboBox*>(QStringLiteral("textStyle"))->setCurrentIndex(1);
    CHECK(dialog.styles().styles[0].textStyle == table.styles[1]);
}

TEST_CASE("Glyphs fill the frame of the model with any font", "[ui][text][render]") {
    for (const char* font : {"Arial", "Courier New", "Verdana", "Czcionka, której nie ma"}) {
        INFO(font);
        geo::Text text{{0.0, 0.0}, 40.0, geo::Angle{}, "HHHH"};
        text.style.font = font;
        const auto plain = inkOf(text);
        CHECK(std::abs(plain.height() - 40) <= 2);
        CHECK(std::abs(plain.bottom() - 99) <= 1);
        CHECK(plain.width() <= text.lineWidth("HHHH") + 1.0);
        CHECK(plain.width() >= 0.85 * text.lineWidth("HHHH"));

        text.oblique = geo::Angle::fromDegrees(45.0);
        const auto slanted = inkOf(text);
        CHECK(std::abs(slanted.width() - plain.width() - 40) <= 4); // serifs move by their thickness
        CHECK(std::abs(slanted.left() - plain.left()) <= 1);
    }
}

TEST_CASE("Letters made of single lines are as visible as other lines", "[ui][text][render]") {
    if (!QFontDatabase::families().contains(QStringLiteral("Simplex"))) {
        SKIP("Simplex comes with AutoCAD and is not installed here");
    }
    geo::Text text{{0.0, 0.0}, 40.0, geo::Angle{}, "HHH"};
    text.style.font = "Simplex";
    CHECK(std::abs(inkOf(text).height() - 40) <= 3);
}
