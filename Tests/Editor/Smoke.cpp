#include <QAction>
#include <QSettings>
#include <QLineEdit>
#include <QInputMethodEvent>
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
		Window.resize(1440, 900);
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
		QAction* English = Window.findChild<QAction*>("en-US");
		QAction* Japanese = Window.findChild<QAction*>("ja-JP");
		if (!English || !Japanese || !Japanese->isChecked() || Lock->text() != "ロック")
		{
			return 11;
		}
		const double Before = Count->value();
		if (Before <= 0 || !Window.grab().save(QApplication::applicationDirPath() + "/Preview.png"))
		{
			return 4;
		}
		QLineEdit* Name = Window.findChild<QLineEdit*>("LayerName");
		QLineEdit* Search = Window.findChild<QLineEdit*>("PresetSearch");
		QPushButton* Compare = Window.findChild<QPushButton*>("Compare");
		if (!Name || !Search || !Compare)
		{
			return 14;
		}
		const QString LayerName = Name->text();
		Lock->click();
		QInputMethodEvent Preedit("ひ", {});
		QApplication::sendEvent(Search, &Preedit);
		English->trigger();
		if (Lock->text() != "ロック")
		{
			return 15;
		}
		QInputMethodEvent Done;
		QApplication::sendEvent(Search, &Done);
		QApplication::processEvents();
		if (!Lock->isChecked() || Lock->text() != "Lock" || QSettings().value("DisplayLanguage").toString() != "en-US")
		{
			return 12;
		}
		Japanese->trigger();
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
		const QString Title = Window.windowTitle();
		English->trigger();
		QApplication::processEvents();
		if (!Accept->isEnabled() || Accept->text() != "Apply" || Seek->value() != 5000 ||
		    Count->value() != 24 || Name->text() != LayerName || Window.windowTitle() != Title ||
		    !Window.grab().save(QApplication::applicationDirPath() + "/English.png"))
		{
			return 13;
		}
		Compare->click();
		if (Compare->text() != "Show proposal" || !Accept->isEnabled())
		{
			return 16;
		}
		Compare->click();
		Accept->click();
		Japanese->trigger();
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
