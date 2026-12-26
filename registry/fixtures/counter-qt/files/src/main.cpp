#include "counter_window.hpp"

#include <QApplication>

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    CounterWindow window;
    window.show();
    return application.exec();
}
