// Runs the app load tests inside a QApplication, without a screen, like the app
// tests (tests/app/main.cpp).

#include <catch2/catch_session.hpp>

#include <QApplication>

int main(int argc, char** argv) {
    qputenv("QT_QPA_PLATFORM", "offscreen");
    QApplication app(argc, argv);
    return Catch::Session().run(argc, argv);
}
