#include <functional>
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFile>
#include <QImage>
#include <QLabel>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QHostAddress>
#include <QItemSelectionModel>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLineEdit>
#include <QMainWindow>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProcess>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>

namespace GEE::Editor
{
	namespace
	{
		// GUI と同じスレッドで接続待ちを行うため、待機中もイベントを処理する。
		template<typename T>
		bool WaitUntil(T IsComplete)
		{
			QElapsedTimer Timer;
			Timer.start();
			while (!IsComplete() && Timer.elapsed() < 8000)
			{
				QApplication::processEvents(QEventLoop::AllEvents, 20);
				QThread::msleep(2);
			}
			return IsComplete();
		}

		class FHost
		{
		public:
			bool Start(QMainWindow& Window)
			{
				Window.findChild<QPushButton*>("External")->click();
				const QString Instance = Window.findChild<QLineEdit*>("Instance")->text();
				Process.start(QApplication::applicationFilePath(), {"--mcp", Instance});
				if (Instance.isEmpty() || !Process.waitForStarted(5000))
				{
					return false;
				}
				const QJsonObject Info{{"name", "test"}, {"version", "1"}};
				const QJsonObject Init = Send("initialize", {{"protocolVersion", "2025-11-25"},
				    {"capabilities", QJsonObject{}}, {"clientInfo", Info}});
				if (Init.value("result").toObject().value("protocolVersion") != "2025-11-25" ||
				    Send("tools/list", {}).value("error").toObject().value("code").toInt() != -32002)
				{
					return false;
				}
				Process.write("{\"jsonrpc\":\"2.0\",\"method\":\"notifications/initialized\"}\n");
				const QJsonArray Tools = Send("tools/list", {}).value("result").toObject().value("tools").toArray();
				return Tools.size() == 4 && !QJsonDocument(Tools).toJson().contains("../effect-data") &&
				       Call("gee_context").value("code") == "permissionDenied";
			}

			QJsonObject Send(const QString& Method, const QJsonObject& Params)
			{
				const QJsonObject Message{{"jsonrpc", "2.0"}, {"id", ++Id}, {"method", Method}, {"params", Params}};
				Process.write(QJsonDocument(Message).toJson(QJsonDocument::Compact) + '\n');
				if (!WaitUntil([&]() { return Process.canReadLine() || Process.state() == QProcess::NotRunning; }))
				{
					return {};
				}
				const QJsonObject Response = QJsonDocument::fromJson(Process.readLine()).object();
				return Response.value("id").toInt() == Id ? Response : QJsonObject{};
			}

			QJsonObject Call(const QString& Name, const QJsonObject& Arguments = {})
			{
				const QJsonObject Result = Send("tools/call", {{"name", Name}, {"arguments", Arguments}}).value("result").toObject();
				const QJsonArray Content = Result.value("content").toArray();
				const QJsonObject Data = Result.value("structuredContent").toObject();
				if (Content.size() != 1 || Result.value("isError").toBool() != Data.contains("code") ||
				    QJsonDocument::fromJson(Content.first().toObject().value("text").toString().toUtf8()).object() != Data)
				{
					return {};
				}
				return Data;
			}

			QProcess Process;
			int Id = 0;
		};

		void Grant(QMainWindow& Window)
		{
			QTimer::singleShot(0, &Window, []()
			{
				if (QMessageBox* Permission = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
				{
					Permission->button(QMessageBox::Yes)->click();
				}
			});
			Window.findChild<QPushButton*>("AllowMcp")->click();
		}

		QJsonObject SetCount(const QJsonValue& Target, int Count)
		{
			return {{"op", "set"}, {"target", Target}, {"property", "emit.count"}, {"unit", "count"}, {"value", Count}};
		}

		QJsonObject Proposal(const QJsonObject& Request, const QJsonArray& Operations)
		{
			return {{"version", 1}, {"requestId", Request.value("requestId")}, {"operations", Operations}};
		}

		// 読込時には正常でも、依頼開始前に破損した素材を新しい参照に使わせない。
		int TestNewReferences(QMainWindow& Window, FHost& Host, const QString& Directory, const QString& ImagePath)
		{
			QTableWidget* Rows = Window.findChild<QTableWidget*>();
			Rows->setCurrentCell(1, 0);
			Window.findChild<QCheckBox*>("Lock")->click();
			const QString Input = Directory + "/input.obj";
			QFile File(Input);
			const QByteArray Triangle = "v 0 0 0\nv 1 0 0\nv 0 1 0\nvt 0 0\nvt 1 0\nvt 0 1\nf 1/1 2/2 3/3\n";
			if (!File.open(QIODevice::WriteOnly) || File.write(Triangle) != Triangle.size())
			{
				return 205;
			}
			File.close();
			const auto Import = [&]()
			{
				QTimer::singleShot(0, &Window, [Input]()
				{
					if (QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
					{
						Dialog->selectFile(Input);
						static_cast<QDialog*>(Dialog)->accept();
					}
				});
				Window.findChild<QPushButton*>("ImportMesh")->click();
				return Window.findChild<QComboBox*>("Mesh")->currentData().toString();
			};
			const QString Mesh = Import();
			const QString Other = Import();
			if (Mesh.isEmpty() || Other.isEmpty() || Mesh == Other)
			{
				return 206;
			}
			const auto Corrupt = [](const QString& Path)
			{
				QFile Broken(Path);
				return Broken.open(QIODevice::WriteOnly) && Broken.write("broken") == 6;
			};
			const QString MeshPath = Directory + "/assets/" + Mesh + ".obj";
			if (!Corrupt(MeshPath))
			{
				return 207;
			}
			const QJsonObject Request = Host.Call("gee_begin", {{"mode", "edit"}});
			const QJsonValue Target = Request.value("targets").toArray().at(0).toObject().value("id");
			const QJsonObject Assign{{"op", "set"}, {"target", Target}, {"property", "shape.asset"},
			                         {"unit", "assetId"}, {"value", Mesh}};
			QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
			if (Host.Call("gee_propose", Proposal(Request, {Assign})).value("code") != "missingAsset" || Accept->isEnabled())
			{
				return 208;
			}

			// 層を消して登録済みの素材を残し、空作品からの提案で確認する。
			Rows->selectAll();
			Window.findChild<QAction*>("Remove")->trigger();
			if (Rows->rowCount() || !Corrupt(ImagePath))
			{
				return 209;
			}
			const auto Create = [&]() { return Host.Call("gee_begin", {{"mode", "create"}}); };
			const QJsonObject First = Create();
			const QJsonArray Examples = First.value("examples").toArray();
			QJsonObject Layer = Examples.at(0).toObject();
			QJsonObject Surface = Layer.value("surface").toObject();
			Surface["mask"] = QFileInfo(ImagePath).completeBaseName();
			Layer["surface"] = Surface;
			const auto Submit = [&](const QJsonObject& Start)
			{
				const QJsonObject Good{{"op", "add"}, {"layer", Examples.at(1)}};
				const QJsonObject Added{{"op", "add"}, {"layer", Layer}};
				return Host.Call("gee_propose", Proposal(Start, {Good, Added}));
			};
			if (Submit(First).value("code") != "missingAsset" || Accept->isEnabled() ||
			    !QFile::remove(ImagePath) || !QFile::copy(Directory + "/input.png", ImagePath))
			{
				return 210;
			}
			Layer["shape"] = QJsonObject{{"kind", "mesh"}, {"asset", Mesh}};
			if (Submit(Create()).value("code") != "missingAsset" || Accept->isEnabled() ||
			    !QFile::remove(MeshPath) || !QFile::copy(Input, MeshPath))
			{
				return 211;
			}
			if (Submit(Create()).value("status") != "pending" || !Accept->isEnabled() || Rows->rowCount())
			{
				return 212;
			}
			Window.findChild<QPushButton*>("Discard")->click();
			// 一括削除と二つのメッシュ取込を戻し、後続のオフライン編集に引き継ぐ。
			QAction* Undo = Window.findChild<QAction*>("Undo");
			Undo->trigger();
			Undo->trigger();
			Undo->trigger();
			Rows->setCurrentCell(0, 0);
			return Rows->rowCount() == 3 ? 0 : 213;
		}

		// パレットだけが異なる同一サイズの PNG を作り、作品側のコピーを更新する。
		int TestAssetChanges(QMainWindow& Window, FHost& Host, const QString& Directory,
		                     const std::function<QImage()>& Read, const QJsonValue& Sparks, const QJsonValue& Flash)
		{
			const QString Input = Directory + "/input.png";
			QImage Image(4, 4, QImage::Format_Indexed8);
			Image.setColor(0, qRgb(255, 80, 20));
			Image.fill(0);
			if (!Image.save(Input))
			{
				return 150;
			}
			QTimer::singleShot(0, &Window, [Input]()
			{
				if (QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
				{
					Dialog->selectFile(Input);
					static_cast<QDialog*>(Dialog)->accept();
				}
			});
			Window.findChild<QPushButton*>("Import")->click();
			const QDir Folder(Directory + "/assets");
			const QStringList Files = Folder.entryList({"*.png"}, QDir::Files);
			if (Files.size() != 1)
			{
				return 151;
			}
			const QString Path = Folder.filePath(Files.first());
			const QDateTime Time = QFileInfo(Path).lastModified();
			const qint64 Size = QFileInfo(Path).size();
			const auto SetTime = [&](const QDateTime& Stamp)
			{
				QFile File(Path);
				if (!File.open(QIODevice::ReadWrite) || !File.setFileTime(Stamp, QFileDevice::FileModificationTime))
				{
					return false;
				}
				File.close();
				return QFileInfo(Path).lastModified() == Stamp;
			};
			const auto Begin = [&]() { return Host.Call("gee_begin", {{"mode", "edit"}}); };
			const auto Submit = [&](const QJsonObject& Request, const QJsonObject& Edit)
			{
				return Host.Call("gee_propose", Proposal(Request, {Edit}));
			};
			QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
			QPushButton* Discard = Window.findChild<QPushButton*>("Discard");
			QCheckBox* Sheet = Window.findChild<QCheckBox*>("Sheet");
			if (!Sheet || !Sheet->isEnabled())
			{
				return 188;
			}
			Sheet->click();
			QJsonObject Grid = SetCount(Sparks, 3);
			Grid["property"] = "surface.sheet.columns";
			if (Submit(Begin(), Grid).value("code") != "invalidValue" || Accept->isEnabled())
			{
				return 189;
			}
			// ディスク上の画像だけが3列に分割できても、再読込までは表示中の幅4pxで判定する。
			QPushButton* Reload = Window.findChild<QPushButton*>("ReloadAssets");
			if (!Image.scaled(6, 4).save(Path) || Submit(Begin(), Grid).value("code") != "invalidValue" || Accept->isEnabled())
			{
				return 195;
			}
			Reload->click();
			if (Submit(Begin(), Grid).value("status") != "pending")
			{
				return 196;
			}
			Discard->click();
			if (!Image.save(Path))
			{
				return 197;
			}
			// 表示中の幅6pxだけが3列に分割できる逆方向も、手動と提案の両方で拒否する。
			QDoubleSpinBox* Columns = Window.findChild<QDoubleSpinBox*>("surface.sheet.columns");
			Columns->setValue(3);
			if (Columns->value() != 1 || Submit(Begin(), Grid).value("code") != "invalidValue" || Accept->isEnabled())
			{
				return 202;
			}
			Reload->click();
			Grid["value"] = 2;
			if (Submit(Begin(), Grid).value("status") != "pending")
			{
				return 190;
			}
			Discard->click();
			Window.findChild<QAction*>("Undo")->trigger();
			// ファイル自体は残したまま PNG を破損させ、マスクへの割当と他の変更をまとめて拒否させる。
			const QJsonObject Mask{{"op", "set"}, {"target", Sparks}, {"property", "surface.mask"},
			                       {"unit", "assetId"}, {"value", QFileInfo(Path).completeBaseName()}};
			QFile Broken(Path);
			if (!Broken.open(QIODevice::WriteOnly) || Broken.write("broken") != 6)
			{
				return 198;
			}
			Broken.close();
			if (Submit(Begin(), Mask).value("code") != "missingAsset" || Accept->isEnabled())
			{
				return 201;
			}
			QTimer::singleShot(0, &Window, []()
			{
				if (QMessageBox* Box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
				{
					Box->accept();
				}
			});
			Reload->click();
			const QJsonObject Invalid = Begin();
			if (!Invalid.value("assets").toArray().isEmpty() ||
			    Host.Call("gee_propose", Proposal(Invalid, {SetCount(Sparks, 12), Mask})).value("code") != "missingAsset" ||
			    Accept->isEnabled() || Window.findChild<QDoubleSpinBox*>("BurstCount")->value() != 24 || !Image.save(Path))
			{
				return 199;
			}
			Reload->click();
			if (Submit(Begin(), Mask).value("status") != "pending")
			{
				return 200;
			}
			Discard->click();
			const QJsonObject Pending = Begin();
			Image.setColor(0, qRgb(20, 80, 255));
			if (!Image.save(Path) || !SetTime(Time) || QFileInfo(Path).size() != Size ||
			    QImage(Path).pixel(0, 0) != Image.pixel(0, 0))
			{
				return 152;
			}
			const QJsonObject Edit = SetCount(Sparks, 12);
			const bool bStale = Submit(Pending, Edit).value("code") == "staleRequest";
			if (Discard->isEnabled())
			{
				Discard->click();
			}
			const QJsonObject Change = Submit(Begin(), Edit);
			if (Change.value("status") != "pending" || !QFile::remove(Path) || !QFile::copy(Input, Path) ||
			    !SetTime(Time) || QFileInfo(Path).size() != Size)
			{
				return 153;
			}
			Accept->click();
			const QJsonObject State = Host.Call("gee_status", {{"proposalId", Change.value("proposalId")}});
			const bool bRejected = State.value("status") == "expired" &&
			    Window.findChild<QDoubleSpinBox*>("BurstCount")->value() == 24;
			if (State.value("status") == "applied")
			{
				Window.findChild<QAction*>("Undo")->trigger();
			}

			// 言語切替だけで候補が失効した直後、次の操作より前に実際の描画結果を照合する。
			QTableWidget* Rows = Window.findChild<QTableWidget*>();
			Rows->setCurrentCell(2, 0);
			QLabel* Title = Window.findChild<QLabel*>("CompositionTitle");
			Window.findChild<QAction*>("en-US")->trigger();
			const QString OriginalTitle = Title->text();
			Window.findChild<QAction*>("ja-JP")->trigger();
			const QImage Original = Read();
			const QJsonObject Hide{{"op", "set"}, {"target", Flash}, {"property", "visible"}, {"unit", "bool"}, {"value", false}};
			const QJsonObject Preview = Submit(Begin(), Hide);
			const QImage Candidate = Read();
			if (Preview.value("status") != "pending" || Original.isNull() || Candidate.isNull() ||
			    Original == Candidate || !SetTime(Time.addSecs(10)))
			{
				return 154;
			}
			Window.findChild<QAction*>("en-US")->trigger();
			const bool bRestored = !Accept->isEnabled() && Read() == Original && Title->text() == OriginalTitle;
			const bool bExpired = Host.Call("gee_status", {{"proposalId", Preview.value("proposalId")}})
			    .value("status") == "expired";
			Window.findChild<QAction*>("ja-JP")->trigger();
			Rows->setCurrentCell(0, 0);
			// 失敗ビットは応答時、採用時、表示復元、状態照合の順。
			const int Failures = (!bStale ? 1 : 0) | (!bRejected ? 2 : 0) | (!bRestored ? 4 : 0) | (!bExpired ? 8 : 0);
			return Failures ? 160 + Failures : TestNewReferences(Window, Host, Directory, Path);
		}

		// 固定応答の HTTP サーバー。実モデルの生成能力とは別に送信範囲と応答の適用先を検査する。
		bool TestModel(QMainWindow& Window, bool bCreate)
		{
			QTcpServer Mock;
			if (!Mock.listen(QHostAddress::LocalHost, 0))
			{
				return false;
			}
			QTimer::singleShot(0, &Window, [&]()
			{
				QWidget* Dialog = QApplication::activeModalWidget();
				Dialog->findChild<QSpinBox*>("ModelPort")->setValue(Mock.serverPort());
				Dialog->findChild<QLineEdit*>("ModelName")->setText("fixture");
				Dialog->findChild<QPlainTextEdit*>("Prompt")->setPlainText(bCreate ? "閃光を作成" : "火花を半分に");
				Dialog->findChild<QPushButton*>("SendModel")->click();
			});
			Window.findChild<QPushButton*>("AskModel")->click();
			if (!WaitUntil([&]() { return Mock.hasPendingConnections(); }))
			{
				return false;
			}
			QTcpSocket* Peer = Mock.nextPendingConnection();
			QByteArray Bytes;
			QJsonObject Body;
			if (!WaitUntil([&]()
			{
				Bytes += Peer->readAll();
				const qsizetype Split = Bytes.indexOf("\r\n\r\n");
				if (Split >= 0)
				{
					Body = QJsonDocument::fromJson(Bytes.mid(Split + 4)).object();
				}
				return !Body.isEmpty();
			}) || !Bytes.startsWith("POST /v1/chat/completions ") || Body.value("model") != "fixture" ||
			    Bytes.contains("First Effect") || Bytes.contains("Empty.gee.json"))
			{
				return false;
			}
			const QJsonArray Messages = Body.value("messages").toArray();
			const QByteArray Input = Messages.last().toObject().value("content").toString().toUtf8();
			const QJsonObject Context = QJsonDocument::fromJson(Input).object().value("context").toObject();
			const QJsonArray Values = Context.value(bCreate ? "examples" : "targets").toArray();
			if ((bCreate && Values.size() < 3) || (!bCreate && Values.size() != 1))
			{
				return false;
			}
			const QJsonObject Operation = bCreate ? QJsonObject{{"op", "add"}, {"layer", Values.at(2)}} :
			    SetCount(Values.first().toObject().value("id"), 12);
			const QString Text = QString::fromUtf8(QJsonDocument(Proposal(Context, {Operation})).toJson(QJsonDocument::Compact));
			const QJsonObject Choice{{"message", QJsonObject{{"role", "assistant"}, {"content", Text}}}, {"finish_reason", "stop"}};
			const QByteArray Response = QJsonDocument(QJsonObject{{"choices", QJsonArray{Choice}}}).toJson();
			Peer->write("HTTP/1.1 200 OK\r\nContent-Type: application/json\r\nConnection: close\r\nContent-Length: " +
			            QByteArray::number(Response.size()) + "\r\n\r\n" + Response);
			Peer->disconnectFromHost();
			return WaitUntil([&]() { return Window.findChild<QPushButton*>("Accept")->isEnabled(); });
		}
	}

	int RunProposalTest(QMainWindow& Window, const QString& Directory, const std::function<QImage()>& Read)
	{
		QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
		QPushButton* Discard = Window.findChild<QPushButton*>("Discard");
		QDoubleSpinBox* Count = Window.findChild<QDoubleSpinBox*>("BurstCount");
		QTableWidget* Rows = Window.findChild<QTableWidget*>();
		QAction* Undo = Window.findChild<QAction*>("Undo");
		QAction* Redo = Window.findChild<QAction*>("Redo");
		if (!TestModel(Window, true) || Rows->rowCount())
		{
			return 130;
		}
		Discard->click();
		FHost Host;
		if (!Host.Start(Window))
		{
			return 131;
		}
		Grant(Window);
		const QJsonObject Create = Host.Call("gee_begin", {{"mode", "create"}});
		const QJsonArray Examples = Create.value("examples").toArray();
		if (Examples.size() < 3 || Host.Call("gee_begin", {{"mode", "create"}}).value("code") != "busy" ||
		    Host.Send("tools/call", {{"name", "gee_accept"}}).value("error").toObject().value("code").toInt() != -32602 ||
		    Host.Send("tools/call", {{"name", "gee_context"}, {"arguments", QJsonObject{{"path", "x"}}}})
		        .value("error").toObject().value("code").toInt() != -32602)
		{
			return 132;
		}
		QJsonArray Adds;
		for (int Index = 0; Index < 3; ++Index)
		{
			QJsonObject Layer = Examples.at(Index).toObject();
			if (Index == 0)
			{
				QJsonObject Emit = Layer.value("emit").toObject();
				Emit["count"] = 24;
				Layer["emit"] = Emit;
			}
			Adds.append(QJsonObject{{"op", "add"}, {"layer", Layer}});
		}
		const QJsonObject Initial = Proposal(Create, Adds);
		const QJsonObject Preview = Host.Call("gee_propose", Initial);
		const QJsonArray Delta = Preview.value("differences").toArray();
		const QJsonObject Query{{"proposalId", Preview.value("proposalId")}};
		if (Preview.value("status") != "pending" || Delta.size() != 3 || Rows->rowCount() || !Accept->isEnabled() ||
		    Host.Call("gee_propose", Initial).value("code") != "alreadySubmitted")
		{
			return 133;
		}
		Accept->click();
		if (Rows->rowCount() != 3 || Host.Call("gee_status", Query).value("status") != "applied")
		{
			return 134;
		}
		Undo->trigger();
		if (Rows->rowCount())
		{
			return 135;
		}
		Redo->trigger();
		Rows->setCurrentCell(1, 0);
		Window.findChild<QCheckBox*>("Lock")->click();
		Rows->setCurrentCell(0, 0);
		const QJsonValue Sparks = Delta.first().toObject().value("target");
		const QJsonValue Ring = Delta.at(1).toObject().value("target");
		const auto Begin = [&]() { return Host.Call("gee_begin", {{"mode", "edit"}}); };
		const QJsonObject Edit = SetCount(Sparks, 12);
		const QJsonObject Radius{{"op", "set"}, {"target", Ring}, {"property", "shape.radius"}, {"unit", "m"}, {"value", 2}};
		const QJsonObject Mixed = Host.Call("gee_propose", Proposal(Begin(), {Edit, Radius}));
		if (Mixed.value("code") != "outOfScope" || Mixed.value("operationIndex").toInt() != 1 ||
		    Count->value() != 24 || Accept->isEnabled())
		{
			return 136;
		}
		Rows->selectionModel()->select(Rows->model()->index(1, 0),
		    QItemSelectionModel::Select | QItemSelectionModel::Rows);
		if (Host.Call("gee_propose", Proposal(Begin(), {Edit, Radius})).value("code") != "locked" || Accept->isEnabled())
		{
			return 146;
		}
		// 削除でもロックした操作の位置を示し、先行する別の層の変更を残さない。
		const QJsonObject RemoveRing{{"op", "remove"}, {"target", Ring}};
		const QJsonObject Rejected = Host.Call("gee_propose", Proposal(Begin(), {Edit, RemoveRing}));
		if (Rejected.value("code") != "locked" || Rejected.value("operationIndex").toInt() != 1 ||
		    Rejected.value("target") != Ring || Accept->isEnabled() || Count->value() != 24 || Rows->rowCount() != 3)
		{
			return 203;
		}
		Rows->clearSelection();
		Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		const QJsonObject Parent{{"op", "set"}, {"target", Sparks}, {"property", "parent"},
		                         {"unit", "layerId"}, {"value", "missing"}};
		if (Host.Call("gee_propose", Proposal(Begin(), {Parent})).value("code") != "invalidReference" ||
		    Accept->isEnabled() || Count->value() != 24)
		{
			return 204;
		}
		const QJsonObject Key{{"id", "extra"}, {"time", 0.2}, {"value", 0.5}, {"interpolation", "linear"}};
		const QJsonObject Put{{"op", "putKey"}, {"target", Sparks}, {"property", "surface.opacity"},
		                      {"axis", "life"}, {"unit", "ratio"}, {"key", Key}};
		const QJsonObject RemoveKey{{"op", "removeKey"}, {"target", Sparks},
		                            {"property", "surface.opacity"}, {"keyId", "a"}};
		const QJsonObject Keys = Host.Call("gee_propose", Proposal(Begin(), {Put, RemoveKey}));
		if (Keys.value("status") != "pending" || Keys.value("differences").toArray().size() != 1)
		{
			return 147;
		}
		Rows->setCurrentCell(2, 0);
		if (Accept->isEnabled() ||
		    Host.Call("gee_status", {{"proposalId", Keys.value("proposalId")}}).value("status") != "expired")
		{
			return 148;
		}
		Rows->setCurrentCell(0, 0);
		if (Host.Call("gee_propose", Proposal(Begin(), {QJsonObject{{"op", "remove"}, {"target", Sparks}}}))
		        .value("status") != "pending" || Rows->rowCount() != 3)
		{
			return 149;
		}
		Discard->click();
		const QJsonObject Old = Begin();
		Count->setValue(23);
		Undo->trigger();
		if (Host.Call("gee_propose", Proposal(Old, {Edit})).value("code") != "staleRequest" || Count->value() != 24)
		{
			return 137;
		}
		const QJsonObject Change = Host.Call("gee_propose", Proposal(Begin(), {Edit}));
		const QJsonObject Status{{"proposalId", Change.value("proposalId")}};
		if (Change.value("status") != "pending" || Count->value() != 24)
		{
			return 138;
		}
		Discard->click();
		if (Host.Call("gee_status", Status).value("status") != "discarded" || !TestModel(Window, false))
		{
			return 139;
		}
		Accept->click();
		if (Count->value() != 12)
		{
			return 140;
		}
		Undo->trigger();
		if (Count->value() != 24 || Host.Call("gee_propose", Proposal(Begin(), {Edit})).value("status") != "pending")
		{
			return 141;
		}
		Host.Process.closeWriteChannel();
		if (!WaitUntil([&]() { return !Accept->isEnabled() && Host.Process.state() == QProcess::NotRunning; }) ||
		    !Host.Start(Window))
		{
			return 142;
		}
		Grant(Window);
		if (Host.Call("gee_status", Status).value("code") != "unknownProposal")
		{
			return 143;
		}
		const int AssetResult = TestAssetChanges(Window, Host, Directory, Read, Sparks, Delta.at(2).toObject().value("target"));
		if (AssetResult)
		{
			return AssetResult;
		}
		Window.findChild<QPushButton*>("External")->click();
		Count->setValue(19);
		if (Count->value() != 19 || !WaitUntil([&]() { return Host.Process.state() == QProcess::NotRunning; }))
		{
			return 144;
		}
		Window.findChild<QAction*>("SaveProject")->trigger();
		return Window.close() ? 0 : 145;
	}
}
