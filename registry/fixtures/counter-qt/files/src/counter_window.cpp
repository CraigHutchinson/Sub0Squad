#include "counter_window.hpp"

#include <QKeyEvent>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

struct CounterWindow::Parts
{
    QLabel* count = nullptr;
    int value = 0;

    void set(int next)
    {
        value = next;
        count->setText(QString::number(value));
    }
};

CounterWindow::CounterWindow(QWidget* parent) : QWidget(parent), parts(std::make_unique<Parts>())
{
    setWindowTitle("Counter");
    auto* layout = new QVBoxLayout(this);
    parts->count = new QLabel("0");
    parts->count->setObjectName("count");
    auto* add = new QPushButton("&Add");
    add->setObjectName("add");
    auto* reset = new QPushButton("&Reset");
    reset->setObjectName("reset");
    for (QWidget* w : std::initializer_list<QWidget*>{parts->count, add, reset}) layout->addWidget(w);
    connect(add, &QPushButton::clicked, this, [this] { parts->set(parts->value + 1); });
    connect(reset, &QPushButton::clicked, this, [this] { parts->set(0); });
}

CounterWindow::~CounterWindow() = default;

void CounterWindow::keyPressEvent(QKeyEvent* event)
{
    if (event->text() == "+") parts->set(parts->value + 1);
    else QWidget::keyPressEvent(event);
}
