#pragma once
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>

namespace GEE::AI
{
	/** ループバックの Chat Completions に一件の提案を依頼する。応答の所有権は呼出側。 */
	QNetworkReply* RequestProposal(QNetworkAccessManager& Network, int Port, const QString& Model,
	                               const QString& Prompt, const QJsonObject& Context);
	/** 応答中の JSON オブジェクトのみを返す。文章から命令を推測しない。 */
	QJsonObject ReadProposal(QNetworkReply& Reply);
}
