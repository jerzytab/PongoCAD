#include <microcad/ui/SplashScreen.hpp>

#include <catch2/catch_test_macros.hpp>

#include <QCoreApplication>
#include <QDialog>
#include <QImage>
#include <QKeyEvent>

using microcad::ui::SplashScreen;

TEST_CASE("The splash screen shows the version without an empty patch number", "[ui][splash]") {
    CHECK(SplashScreen::shortVersion(QStringLiteral("1.0.0")) == QLatin1String{"1.0"});
    CHECK(SplashScreen::shortVersion(QStringLiteral("1.0.2")) == QLatin1String{"1.0.2"});
    CHECK(SplashScreen::shortVersion(QStringLiteral("1.0")) == QLatin1String{"1.0"});
}

TEST_CASE("The splash screen is sharp and says what goes on", "[ui][splash]") {
    const auto plain = SplashScreen::picture(QStringLiteral("1.0.0"), QStringLiteral("Universalis"), 1.0);
    const auto dense = SplashScreen::picture(QStringLiteral("1.0.0"), QStringLiteral("Universalis"), 2.0);
    CHECK(dense.width() == 2 * plain.width());
    CHECK(dense.deviceIndependentSize() == plain.deviceIndependentSize());
    CHECK(plain.toImage() != SplashScreen::picture(QStringLiteral("1.0.0"), {}, 1.0).toImage());

}

TEST_CASE("The splash screen gives way to the user and to dialogs", "[ui][splash]") {
    SplashScreen splash{QStringLiteral("1.0.0"), QStringLiteral("Universalis")};
    splash.say(SplashScreen::Step::Window);
    CHECK(splash.isVisible());
    const auto first = splash.grab().toImage();
    splash.say(SplashScreen::Step::Arrangement);
    CHECK(splash.grab().toImage() != first);

    QWidget window;
    window.show();
    splash.leaveOver(window);
    QCoreApplication::processEvents();
    CHECK(splash.isVisible()); // the window can be used meanwhile
    SECTION("a key") {
        QKeyEvent press{QEvent::KeyPress, Qt::Key_L, Qt::NoModifier, QStringLiteral("l")};
        QCoreApplication::sendEvent(&window, &press);
    }
    SECTION("a dialog") {
        QDialog dialog{&window};
        dialog.show();
    }
    CHECK_FALSE(splash.isVisible());
}
