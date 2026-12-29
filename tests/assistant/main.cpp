#include <catch2/catch_session.hpp>

#include <QCoreApplication>

int main(int argc, char* argv[]) {
    QCoreApplication app{argc, argv};
    // Keys of the tests are kept apart from those of the user.
    QCoreApplication::setOrganizationName(QStringLiteral("PongoCAD-tests"));
    QCoreApplication::setApplicationName(QStringLiteral("pongocad_assistant_tests"));
    return Catch::Session().run(argc, argv);
}
