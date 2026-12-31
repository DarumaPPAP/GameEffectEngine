#include "McpConnection.h"
#include <QCoreApplication>
#include <QRegularExpression>
#include <QTimer>
#include <Windows.h>
#include <array>

namespace GEE::AI
{
	int RunBridge(const QString& Instance)
	{
		// システムの名前付きパイプやリモートパスを接続先に指定させない。
		const QRegularExpression Pattern("\\Agee-[0-9a-f]{8}(?:-[0-9a-f]{4}){3}-[0-9a-f]{12}\\z");
		if (!Pattern.match(Instance).hasMatch())
		{
			return 2;
		}
		const HANDLE Input = GetStdHandle(STD_INPUT_HANDLE);
		const HANDLE Output = GetStdHandle(STD_OUTPUT_HANDLE);
		QLocalSocket Socket;
		Socket.connectToServer(Instance);
		if (!Socket.waitForConnected(5000))
		{
			return 3;
		}
		QObject::connect(&Socket, &QLocalSocket::disconnected, []() { QCoreApplication::quit(); });
		QObject::connect(&Socket, &QLocalSocket::readyRead, [&]()
		{
			const QByteArray Bytes = Socket.readAll();
			qsizetype Offset = 0;
			while (Offset < Bytes.size())
			{
				DWORD Written = 0;
				if (!WriteFile(Output, Bytes.constData() + Offset, static_cast<DWORD>(Bytes.size() - Offset),
				               &Written, nullptr) || Written == 0)
				{
					QCoreApplication::exit(4);
					return;
				}
				Offset += Written;
			}
		});
		// stdin の入力待ち中も Editor 側からの切断に追従する。
		QTimer Timer;
		QObject::connect(&Timer, &QTimer::timeout, [&]()
		{
			DWORD Available = 0;
			if (!PeekNamedPipe(Input, nullptr, 0, nullptr, &Available, nullptr))
			{
				QCoreApplication::quit();
				return;
			}
			std::array<char, 65536> Buffer;
			if (Available && Socket.bytesToWrite() < 65536)
			{
				DWORD Read = 0;
				if (!ReadFile(Input, Buffer.data(), qMin(Available, static_cast<DWORD>(Buffer.size())), &Read, nullptr)
				    || Socket.write(Buffer.data(), Read) != Read)
				{
					QCoreApplication::exit(5);
				}
			}
		});
		Timer.start(10);
		return QCoreApplication::exec();
	}
}
