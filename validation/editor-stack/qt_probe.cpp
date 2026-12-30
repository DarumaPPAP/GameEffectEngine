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
    const char* path = "qt.layer";
    const bool restore = argc == 2 && std::string(argv[1]) == "--restore";
    if (restore && !editor.restore(path)) return 2;
    {
        QMainWindow window;
        auto* dock = new QDockWidget(QStringLiteral("光の粒子"), &window);
        auto* panel = new QWidget(dock);
        auto* layout = new QVBoxLayout(panel);
        auto* count = new QSpinBox(panel);
        count->setRange(0, 10000);
        count->setValue(editor.layer.count);
        auto* half = new QPushButton(QStringLiteral("数を半分に"), panel);
        auto* style = new QPushButton(QStringLiteral("サイズと色を変更"), panel);
        auto* size = new QSpinBox(panel);
        size->setValue(editor.layer.size);
        auto* color = new QSpinBox(panel);
        color->setRange(0, 0xffffff);
        color->setDisplayIntegerBase(16);
        color->setValue(static_cast<int>(editor.layer.color));
        auto* time = new QSlider(Qt::Horizontal, panel);
        time->setRange(0, 300);
        time->setValue(84);
        layout->addWidget(count);
        layout->addWidget(half);
        layout->addWidget(style);
        layout->addWidget(size);
        layout->addWidget(color);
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
        QObject::connect(style, &QPushButton::clicked, panel, [&] {
            auto value = editor.layer;
            value.size = 20;
            value.color = 0xffcc55;
            editor.apply(value);
            size->setValue(editor.layer.size);
            color->setValue(static_cast<int>(editor.layer.color));
        });
        window.resize(1000, 700);
        window.show();
        app.processEvents();
        if (!restore) {
            half->click();
            Session history = editor;
            if (!history.verify()) return 3;
            style->click();
        }
        window.addDockWidget(Qt::LeftDockWidgetArea, dock);
        app.processEvents();
        if (window.dockWidgetArea(dock) != Qt::LeftDockWidgetArea ||
            count->value() != 64 || size->value() != 20 || color->value() != 0xffcc55 || time->value() != 84) return 1;
    }
    return restore || editor.save(path) ? 0 : 1;
}
