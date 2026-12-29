#pragma once
#include <QJsonObject>
#include <QString>

namespace GEE::Editor
{
	/** 表示用の対訳。作品、履歴、コマンドの識別子には使用しない。 */
	class FLocalization final
	{
	public:
		/** 起動時に同梱の対訳を読み、端末の設定を優先する。 */
		FLocalization();
		/** 日本語を優先する場合に真を返す。 */
		bool IsJapanese() const;
		/** 表示だけを切り替え、利用者ごとの設定を保存する。 */
		void Select(bool bJapanese);
		/** 訳が欠けた場合は英語、次にキーを返す。 */
		QString Text(const QString& Key) const;

	private:
		QJsonObject Japanese;
		QJsonObject English;
		bool bUseJapanese = false;
	};
}
