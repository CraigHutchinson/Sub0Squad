#include "calculator_window.hpp"

#include "arithmetic.hpp"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

using arithmetic::Operation;

struct CalculatorWindow::Parts
{
    QLineEdit* first = nullptr;
    QLineEdit* second = nullptr;
    QLabel* result = nullptr;

    void calculate(Operation operation)
    {
        bool firstRead = false, secondRead = false;
        const double a = first->text().toDouble(&firstRead), b = second->text().toDouble(&secondRead);
        if (!firstRead || !secondRead) { result->setText("enter two numbers"); return; }
        const auto value = arithmetic::calculate(a, operation, b);
        result->setText(value ? QString::fromStdString(arithmetic::written(*value)) : "cannot divide by zero");
    }
};

CalculatorWindow::CalculatorWindow(QWidget* parent) : QWidget(parent), parts(std::make_unique<Parts>())
{
    setWindowTitle("Calculator");
    auto* form = new QFormLayout(this);
    parts->first = new QLineEdit;
    parts->first->setObjectName("firstNumber");
    parts->second = new QLineEdit;
    parts->second->setObjectName("secondNumber");
    form->addRow("First number", parts->first);
    form->addRow("Second number", parts->second);
    auto* row = new QHBoxLayout;
    form->addRow(row);
    const struct { const char* name; const char* label; Operation operation; } buttons[] = {{"add", "+", Operation::add},
        {"subtract", "-", Operation::subtract}, {"multiply", "\u00d7", Operation::multiply}, {"divide", "\u00f7", Operation::divide}};
    for (const auto& b : buttons) {
        auto* button = new QPushButton(b.label);
        button->setObjectName(b.name);
        connect(button, &QPushButton::clicked, this, [this, operation = b.operation] { parts->calculate(operation); });
        row->addWidget(button);
    }
    parts->result = new QLabel;
    parts->result->setObjectName("result");
    form->addRow("Result", parts->result);
}

CalculatorWindow::~CalculatorWindow() = default;
