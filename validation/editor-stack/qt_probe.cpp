#include "session.hpp"
#include <QApplication>
#include <QDockWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QSlider>
#include <QSpinBox>
#include <QVBoxLayout>

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    Session editor;
    {
        QMainWindow window;
        auto* dock = new QDockWidget(QStringLiteral("光の粒子"), &window);
        auto* panel = new QWidget(dock);
        auto* layout = new QVBoxLayout(panel);
        auto* count = new QSpinBox(panel);
        count->setRange(0, 10000);
        count->setValue(editor.layer.count);
        auto* half = new QPushButton(QStringLiteral("数を半分に"), panel);
        auto* time = new QSlider(Qt::Horizontal, panel);
        time->setRange(0, 300);
        time->setValue(84);
        layout->addWidget(count);
        layout->addWidget(half);
        layout->addWidget(time);
        dock->setWidget(panel);
        window.addDockWidget(Qt::RightDockWidgetArea, dock);
        QObject::connect(count, &QSpinBox::valueChanged, panel, [&](int n) {
            auto value = editor.layer;
            value.count = n;
            editor.apply(value);
        });
        QObject::connect(half, &QPushButton::clicked, panel, [count] {
            count->setValue(count->value() / 2);
        });
        window.resize(1000, 700);
        window.show();
        app.processEvents();
        half->click();
        window.addDockWidget(Qt::LeftDockWidgetArea, dock);
        app.processEvents();
        if (window.dockWidgetArea(dock) != Qt::LeftDockWidgetArea ||
            count->value() != 64 || time->value() != 84) return 1;
    }
    return editor.verify() ? 0 : 1;
}
