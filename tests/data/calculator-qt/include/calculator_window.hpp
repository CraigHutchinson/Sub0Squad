#pragma once
#include <QWidget>

#include <memory>

/// Two number fields, a button for each operation and the line that shows the result.
class CalculatorWindow : public QWidget
{
    Q_OBJECT
public:
    explicit CalculatorWindow(QWidget* parent = nullptr);
    ~CalculatorWindow() override;

private:
    struct Parts;
    std::unique_ptr<Parts> parts;
};
