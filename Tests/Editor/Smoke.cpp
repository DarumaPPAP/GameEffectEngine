#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QMainWindow>
#include <QFontMetrics>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>

namespace GEE::Editor
{
	// CIで実際の入力部品を操作し、単体テストでは見えない接続ミスを検出する。
	int RunSmokeTest(QMainWindow& Window)
	{
		QApplication::processEvents();
		QDoubleSpinBox* Count = Window.findChild<QDoubleSpinBox*>("BurstCount");
		QSlider* Seek = Window.findChild<QSlider*>("Seek");
		QAction* Undo = Window.findChild<QAction*>("Undo");
		QAction* Redo = Window.findChild<QAction*>("Redo");
		QCheckBox* Lock = Window.findChild<QCheckBox*>("Lock");
		QPushButton* Halve = Window.findChild<QPushButton*>("Halve");
		QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
		if (!Count || !Seek || !Undo || !Redo || !Lock || !Halve || !Accept || !Count->isEnabled())
		{
			return 3;
		}
		const QFontMetrics Font = Halve->fontMetrics();
		if (!Font.inFont(QChar(u'火')) || !Font.inFont(QChar(u'レ')) || !Font.inFont(QChar(u'A')))
		{
			return 10;
		}
		const double Before = Count->value();
		if (Before <= 0 || !Window.grab().save(QApplication::applicationDirPath() + "/Preview.png"))
		{
			return 4;
		}
		Lock->click();
		if (Count->isEnabled() || Halve->isEnabled())
		{
			return 5;
		}
		Lock->click();
		Count->setValue(24);
		Seek->setValue(5000);
		Halve->click();
		if (!Accept->isEnabled() || Count->value() != 24)
		{
			return 6;
		}
		Accept->click();
		if (Count->value() != 12)
		{
			return 7;
		}
		Undo->trigger();
		if (Count->value() != 24)
		{
			return 8;
		}
		Redo->trigger();
		return Count->value() == 12 ? 0 : 9;
	}
}
