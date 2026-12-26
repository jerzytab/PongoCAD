#include <catch2/catch_session.hpp>

#include <QCoreApplication>

int main(int argc, char* argv[]) {
    QCoreApplication app{argc, argv};
    // The engine is unpacked to a folder of the tests.
    QCoreApplication::setOrganizationName(QStringLiteral("PongoCAD-tests"));
    QCoreApplication::setApplicationName(QStringLiteral("pongocad_automation_tests"));
    return Catch::Session().run(argc, argv);
}
