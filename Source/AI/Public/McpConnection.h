#pragma once
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <functional>

namespace GEE::AI
{
	/** 一作品・一接続の受信口。初期化と作品へのアクセス許可は分離する。 */
	class FMcpConnection final : public QObject
	{
	public:
		/** 新しい接続先を発行する。空なら待受失敗。 */
		QString Listen();
		/** 接続元を確認してから現在の接続だけに許可する。 */
		void Allow();
		/** 待受と現在の接続を終了し、許可を破棄する。 */
		void Stop();
		bool IsReady() const { return bReady; }
		bool IsConnected() const { return Client != nullptr; }
		bool IsAllowed() const { return bAllowed; }
		QString Instance() const { return Server.isListening() ? Server.serverName() : QString{}; }

		std::function<void()> Changed;
		std::function<QJsonObject(const QString&, const QJsonObject&)> Call;

	private:
		void Receive();
		QJsonObject Dispatch(const QJsonObject& Message);
		QLocalServer Server;
		QLocalSocket* Client = nullptr;
		bool bAllowed = false;
		bool bInitialized = false;
		bool bReady = false;
	};

	/** 同じ配布物の stdio 専用モード。Editorや作品を起動しない。 */
	int RunBridge(const QString& Instance);
	/** 作品スキーマへの外部参照を同梱の定義に置換する。 */
	QJsonObject ProposalSchema();
}
