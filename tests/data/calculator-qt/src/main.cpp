#include "calculator_window.hpp"

#include <QApplication>

int main(int argc, char** argv)
{
    QApplication application(argc, argv);
    CalculatorWindow window;
    window.show();
    return application.exec();
}
