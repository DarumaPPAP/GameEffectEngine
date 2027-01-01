#pragma once
#include "EditSession.h"
#include <QHash>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <optional>
#include <span>
#include <string>

namespace GEE::Editor
{
	class FComposition;

	/** 一接続の依頼と結果だけを追跡する。作品と履歴は編集セッションに残す。 */
	class FProposalChannel
	{
	public:
		FProposalChannel(Application::FEditSession& InSession, const FComposition& InCanvas,
		                 std::span<const Core::FEffectLayer> InPresets)
		    : Session(InSession), Canvas(InCanvas), Presets(InPresets) {}

		/** ローカルモデルと MCP の共通入口。採用や保存命令は公開しない。 */
		QJsonObject Call(const QString& Name, const QJsonObject& Arguments);
		/** 版、対象または素材の変更で失効した場合だけ真を返す。 */
		bool Expire();
		/** Editor のボタンからのみ呼ぶ。 */
		Editing::FEditResult Accept();
		void Discard();
		bool IsActive() const { return !Request.empty(); }
		QString RequestId() const { return QString::fromStdString(Request); }
		const QJsonArray& Differences() const { return Changes; }

	private:
		QJsonObject Context(bool bDetailed) const;
		QJsonObject Submit(const QJsonObject& Arguments);
		void Finish(const QString& State);
		std::optional<QJsonArray> AssetVersions() const;

		Application::FEditSession& Session;
		const FComposition& Canvas;
		std::span<const Core::FEffectLayer> Presets;
		std::string Request;
		QJsonArray Assets;
		QJsonArray Changes;
		QHash<QString, QString> States;
	};
}
