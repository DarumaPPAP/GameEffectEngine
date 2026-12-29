#include "Localization.h"
#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QLocale>
#include <QSettings>
#include <QStringList>

namespace GEE::Editor
{
	namespace
	{
		QJsonObject ReadCatalog(const QString& Language)
		{
			QFile File(QCoreApplication::applicationDirPath() + "/Localization/" + Language + ".json");
			if (!File.open(QIODevice::ReadOnly))
			{
				return {};
			}
			return QJsonDocument::fromJson(File.readAll()).object();
		}
	}

	FLocalization::FLocalization()
	    : Japanese(ReadCatalog("ja-JP")), English(ReadCatalog("en-US"))
	{
		const QString Language = QSettings().value("DisplayLanguage", QLocale::system().uiLanguages().value(0)).toString();
		bUseJapanese = Language.section('-', 0, 0).compare("ja", Qt::CaseInsensitive) == 0;
	}

	bool FLocalization::IsJapanese() const
	{
		return bUseJapanese;
	}

	void FLocalization::Select(bool bJapanese)
	{
		bUseJapanese = bJapanese;
		QSettings().setValue("DisplayLanguage", bJapanese ? "ja-JP" : "en-US");
	}

	QString FLocalization::Text(const QString& Key) const
	{
		if (bUseJapanese)
		{
			const QString Value = Japanese.value(Key).toString();
			if (!Value.trimmed().isEmpty())
			{
				return Value;
			}
		}
		const QString Value = English.value(Key).toString();
		return Value.trimmed().isEmpty() ? "[" + Key + "]" : Value;
	}
}
