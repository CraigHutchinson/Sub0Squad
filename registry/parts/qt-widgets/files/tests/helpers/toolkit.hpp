#pragma once
// The QApplication of every test executable: tests/helpers/main.cpp makes it before the first TEST case and keeps it to the end, so a test makes none.
#include <QApplication>

namespace check::detail {

struct Toolkit
{
    Toolkit(int& argc, char** argv) : application{argc, argv}
    {
        QApplication::setQuitOnLastWindowClosed(false);
        static QtMessageHandler before = nullptr;
        before = qInstallMessageHandler([](QtMsgType type, const QMessageLogContext& context, const QString& text) {
            if (!text.startsWith(u"This plugin does not support")) before(type, context, text);   // said of every window that has no display
        });
    }
    QApplication application;
};

}  // namespace check::detail
