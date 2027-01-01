#include "ProposalChannel.h"
#include "AssetChecks.h"
#include "Composition.h"
#include "McpConnection.h"
#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QRegularExpression>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <variant>
#include <vector>

namespace GEE::Editor
{
	using namespace Core;
	using namespace Editing;

	namespace
	{
		QJsonObject Invalid()
		{
			return {{"protocolError", true}};
		}

		QJsonObject Reject(const QString& Code, const QString& Reason)
		{
			return {{"code", Code}, {"reason", Reason}};
		}

		bool IsId(const QJsonValue& Value)
		{
			static const QRegularExpression Pattern(QStringLiteral("\\A[a-z][a-z0-9_-]*\\z"));
			return Pattern.match(Value.toString()).hasMatch();
		}

		QJsonValue ToJson(const FValue& Value)
		{
			if (const bool* Flag = std::get_if<bool>(&Value))
			{
				return *Flag;
			}
			if (const std::uint32_t* Integer = std::get_if<std::uint32_t>(&Value))
			{
				return static_cast<qint64>(*Integer);
			}
			if (const double* Number = std::get_if<double>(&Value))
			{
				return *Number;
			}
			if (const std::string* Text = std::get_if<std::string>(&Value))
			{
				return QString::fromStdString(*Text);
			}
			return QJsonValue::Null;
		}

		QJsonObject Element(const std::expected<std::string, Persistence::FDocumentError>& Json)
		{
			return Json ? QJsonDocument::fromJson(QByteArray::fromStdString(*Json)).object() : QJsonObject{};
		}

		QJsonObject PropertyData(const FProperty& Property)
		{
			const QString Type = Property.Type == EValueType::Integer ? "integer" :
			    Property.Type == EValueType::Number ? "number" : Property.Type == EValueType::Boolean ? "boolean" : "string";
			QJsonObject Result{{"id", QString::fromStdString(Property.Id)}, {"type", Type},
			                   {"unit", QString::fromUtf8(Property.Unit.data(), static_cast<qsizetype>(Property.Unit.size()))},
			                   {"value", ToJson(Property.Value)}, {"keyed", Property.bKeyed}, {"editable", Property.bEditable}};
			if (!Property.Choices.front().empty())
			{
				Result["choices"] = QJsonArray{QString::fromLatin1(Property.Choices[0].data()),
				                               QString::fromLatin1(Property.Choices[1].data())};
			}
			if (Property.Minimum)
			{
				Result["min"] = *Property.Minimum;
				Result["exclusiveMinimum"] = Property.bExclusiveMinimum;
			}
			if (Property.Maximum)
			{
				Result["max"] = *Property.Maximum;
			}
			return Result;
		}

		// 未知の項目を読み捨てず、命令ごとの必須項目と個数を同時に確認する。
		std::optional<FCommand> Decode(const QJsonObject& Op)
		{
			const QString Kind = Op.value("op").toString();
			if (Kind == "add" && Op.size() == 2 && Op.value("layer").isObject())
			{
				const std::expected<FEffectLayer, Persistence::FDocumentError> Layer = Persistence::ReadLayerJson(
				    QJsonDocument(Op.value("layer").toObject()).toJson(QJsonDocument::Compact).toStdString());
				if (!Layer)
				{
					return {};
				}
				return FAdd{*Layer};
			}
			if (!IsId(Op.value("target")))
			{
				return {};
			}
			const FLayerId Target{Op.value("target").toString().toStdString()};
			if (Kind == "remove" && Op.size() == 2)
			{
				return FRemove{Target};
			}
			const std::string Property = Op.value("property").toString().toStdString();
			if (Property.empty())
			{
				return {};
			}
			if (Kind == "removeKey" && Op.size() == 4 && IsId(Op.value("keyId")))
			{
				return FRemoveKey{Target, Property, {Op.value("keyId").toString().toStdString()}};
			}
			const std::string Unit = Op.value("unit").toString().toStdString();
			if (Unit.empty())
			{
				return {};
			}
			const QString Axis = Op.value("axis").toString();
			if (Kind == "putKey" && Op.size() == 6 && (Axis == "seconds" || Axis == "life") && Op.value("key").isObject())
			{
				const std::expected<FEffectKey, Persistence::FDocumentError> Key = Persistence::ReadKeyJson(
				    QJsonDocument(Op.value("key").toObject()).toJson(QJsonDocument::Compact).toStdString());
				if (!Key)
				{
					return {};
				}
				return FPutKey{Target, Property, Unit, Axis == "life" ? ETimeAxis::LifeRatio : ETimeAxis::Seconds, *Key};
			}
			if (Kind != "set" || Op.size() != 5)
			{
				return {};
			}
			const QJsonValue Value = Op.value("value");
			if (Value.isString())
			{
				return FSet{Target, Property, Unit, Value.toString().toStdString()};
			}
			if (Value.isBool())
			{
				return FSet{Target, Property, Unit, Value.toBool()};
			}
			if (Value.isDouble())
			{
				const double Number = Value.toDouble();
				if (Unit == "count" && Number >= 0 && Number <= std::numeric_limits<std::uint32_t>::max() &&
				    Number == std::floor(Number))
				{
					return FSet{Target, Property, Unit, static_cast<std::uint32_t>(Number)};
				}
				return FSet{Target, Property, Unit, Number};
			}
			return {};
		}

		QJsonArray Describe(const FChanges& Candidate)
		{
			QJsonArray Result;
			const auto Add = [&](const FLayerId& Target, const std::string& Property, const std::string& Unit,
			                     const QJsonValue& Before, const QJsonValue& After)
			{
				Result.append(QJsonObject{{"target", QString::fromStdString(Target.Value)},
				    {"property", QString::fromStdString(Property)}, {"unit", QString::fromStdString(Unit)},
				    {"before", Before}, {"after", After}});
			};
			for (const FFieldChange& Field : Candidate.Fields)
			{
				Add(Field.After.Target, Field.After.Property, Field.After.Unit, ToJson(Field.Before), ToJson(Field.After.Value));
			}
			for (const FTrackChange& Track : Candidate.Tracks)
			{
				const auto Data = [](const FEffectTrack& Value) -> QJsonValue
				{
					if (Value.Keys.empty())
					{
						return QJsonValue::Null;
					}
					return Element(Persistence::WriteTrackJson(Value));
				};
				Add(Track.Target, Track.Before.PropertyId, Track.Unit, Data(Track.Before), Data(Track.After));
			}
			for (const FLayerChange& Layer : Candidate.Layers)
			{
				const QJsonValue Data = Element(Persistence::WriteLayerJson(Layer.Layer));
				const QJsonValue Empty(QJsonValue::Null);
				Add(Layer.Layer.LayerId, "layer", "layer", Layer.bAdded ? Empty : Data, Layer.bAdded ? Data : Empty);
			}
			return Result;
		}
	}

	QJsonObject FProposalChannel::Context(bool bDetailed) const
	{
		const FEffectDocument& Document = Session.Document();
		const FScope Scope = Session.Scope();
		QJsonArray Selection;
		QJsonArray AssetsList;
		QJsonArray Modes;
		for (const FEffectAsset& Asset : Document.Assets)
		{
			if (!Canvas.HasAsset(Asset.AssetId))
			{
				continue;
			}
			AssetsList.append(QJsonObject{{"id", QString::fromStdString(Asset.AssetId.Value)},
			                             {"kind", Asset.Kind == EAssetKind::Image ? "image" : "mesh"}});
		}
		for (const FLayerId& Id : Scope.Selection)
		{
			const FEffectLayer& Layer = *std::ranges::find(Document.Layers, Id, &FEffectLayer::LayerId);
			QJsonObject Target{{"id", QString::fromStdString(Id.Value)}, {"name", QString::fromStdString(Layer.Name)},
			                   {"locked", std::ranges::contains(Scope.Locks, FLock{Id, {}})}};
			if (bDetailed)
			{
				QJsonArray PropertiesList;
				for (const FProperty& Property : Properties(Layer, Scope))
				{
					if (Property.Type != EValueType::Blend && Property.Type != EValueType::Facing &&
					    Property.Type != EValueType::Points)
					{
						PropertiesList.append(PropertyData(Property));
					}
				}
				Target["properties"] = PropertiesList;
				Target["tracks"] = Element(Persistence::WriteLayerJson(Layer)).value("tracks");
			}
			Selection.append(Target);
		}
		if (Document.Layers.empty())
		{
			Modes.append("create");
		}
		else if (!Selection.isEmpty())
		{
			Modes.append("edit");
		}
		return {{"documentId", QString::fromStdString(Document.DocumentId.Value)},
		        {"revision", static_cast<qint64>(Session.Revision())}, {"duration", Document.DurationSeconds},
		        {"modes", Modes}, {"assets", AssetsList}, {bDetailed ? "targets" : "selection", Selection}};
	}

	// 同じサイズ・更新日時で差し替えられた素材も検出する。パスと内容の要約は接続先に渡さない。
	std::optional<QJsonArray> FProposalChannel::AssetVersions() const
	{
		const std::expected<std::vector<Persistence::FMissingAsset>, Persistence::FDocumentError> Missing = Session.InspectAssets();
		if (!Missing)
		{
			return std::nullopt;
		}
		QJsonArray Versions;
		for (const FEffectAsset& Asset : Session.Document().Assets)
		{
			const QFileInfo Info(QString::fromStdWString((Session.FilePath().parent_path() / Asset.RelativePath).wstring()));
			if (std::ranges::contains(*Missing, Asset.AssetId, &Persistence::FMissingAsset::AssetId))
			{
				Versions.append(QJsonArray{Info.absoluteFilePath(), QJsonValue::Null});
				continue;
			}
			QFile File(Info.absoluteFilePath());
			QCryptographicHash Hash(QCryptographicHash::Sha256);
			if (!File.open(QIODevice::ReadOnly) || !Hash.addData(&File))
			{
				return std::nullopt;
			}
			Versions.append(QJsonArray{Info.absoluteFilePath(), Info.size(), Info.lastModified().toMSecsSinceEpoch(),
			                           QString::fromLatin1(Hash.result().toHex())});
		}
		return Versions;
	}

	void FProposalChannel::Finish(const QString& State)
	{
		if (!Changes.isEmpty())
		{
			States[RequestId()] = State;
		}
		Request.clear();
		Changes = {};
		Assets = {};
	}

	bool FProposalChannel::Expire()
	{
		if (!IsActive())
		{
			return false;
		}
		if (Session.HasRequest(Request))
		{
			const std::optional<QJsonArray> Current = AssetVersions();
			if (Current && Assets == *Current)
			{
				return false;
			}
			Session.Discard();
		}
		Finish("expired");
		return true;
	}

	void FProposalChannel::Discard()
	{
		if (IsActive() && Session.HasRequest(Request))
		{
			Session.Discard();
		}
		Finish("discarded");
	}

	FEditResult FProposalChannel::Accept()
	{
		if (Expire() || Changes.isEmpty())
		{
			return std::unexpected(FValidationError{"", "提案が失効しました"});
		}
		const FEditResult Result = Session.Accept(Request);
		if (Result || !Session.HasRequest(Request))
		{
			Finish(Result ? "applied" : "expired");
		}
		return Result;
	}

	QJsonObject FProposalChannel::Submit(const QJsonObject& Arguments)
	{
		const QString Id = Arguments.value("requestId").toString();
		const QJsonArray Operations = Arguments.value("operations").toArray();
		if (Arguments.size() != 3 || Arguments.value("version") != QJsonValue(1) || !IsId(Id) || Operations.isEmpty())
		{
			if (IsActive() && Id == RequestId() && Changes.isEmpty())
			{
				Discard();
			}
			return Invalid();
		}
		if (States.contains(Id))
		{
			return Reject("alreadySubmitted", "Already submitted");
		}
		if (RequestId() != Id)
		{
			return Reject("staleRequest", "Begin a new request");
		}
		std::vector<FCommand> Commands;
		for (const QJsonValue& Item : Operations)
		{
			const std::optional<FCommand> Command = Decode(Item.toObject());
			if (!Command)
			{
				Discard();
				return Invalid();
			}
			Commands.push_back(*Command);
		}
		const FEditResult Result = Session.Propose(Request, Commands);
		if (!Result)
		{
			Finish("expired");
			const FValidationError& Error = Result.error();
			QString Code = "invalidValue";
			if (Error.Reason == "選択範囲外です")
			{
				Code = "outOfScope";
			}
			else if (Error.Reason.starts_with("ロック"))
			{
				Code = "locked";
			}
			else if (Error.Reason == "変更がありません")
			{
				Code = "noChange";
			}
			else if (Error.Reason.contains("素材"))
			{
				Code = "missingAsset";
			}
			else if (Error.Location.ends_with("/parent") || Error.Reason.contains("参照") || Error.Reason.contains("循環"))
			{
				Code = "invalidReference";
			}
			QJsonObject Failure = Reject(Code, "Proposal rejected: " + Code);
			if (Error.Location.starts_with("/operations/"))
			{
				const int Index = QString::fromStdString(Error.Location).section('/', 2, 2).toInt();
				const QJsonObject Op = Operations.at(Index).toObject();
				Failure["operationIndex"] = Index;
				Failure["target"] = Op.value("target");
				Failure["property"] = Op.value("property");
			}
			return Failure;
		}
		const FChanges& Candidate = *Session.Candidate(false);
		// 読込後から依頼開始までに破損した素材は、登録済みでも新たに割り当てない。
		for (const FFieldChange& Field : Candidate.Fields)
		{
			const std::string* AssetId = std::get_if<std::string>(&Field.After.Value);
			if (Field.After.Unit == "assetId" && AssetId && !CanUseAsset(Session, Canvas, {*AssetId}))
			{
				Discard();
				return Reject("missingAsset", "Unable to read the assigned asset");
			}
		}
		for (const FLayerChange& Change : Candidate.Layers)
		{
			if (!Change.bAdded)
			{
				continue;
			}
			const FEffectSurface& Surface = Change.Layer.Surface;
			const FMeshShape* Mesh = std::get_if<FMeshShape>(&Change.Layer.Shape);
			if ((Surface.ImageId && !CanUseAsset(Session, Canvas, *Surface.ImageId)) ||
			    (Surface.MaskId && !CanUseAsset(Session, Canvas, *Surface.MaskId)) ||
			    (Surface.Dissolve && !CanUseAsset(Session, Canvas, Surface.Dissolve->NoiseId)) ||
			    (Mesh && !CanUseAsset(Session, Canvas, Mesh->AssetId)))
			{
				Discard();
				return Reject("missingAsset", "Unable to read the assigned asset");
			}
		}
		// 複数項目を同時に変える提案は、確定前の最終的な組み合わせで分割数を確認する。
		const bool bCheckSheets = std::ranges::any_of(Candidate.Fields, [](const FFieldChange& Field)
		{
			return Field.After.Property == "surface.image" || Field.After.Property.starts_with("surface.sheet.");
		}) || std::ranges::any_of(Candidate.Layers, [](const FLayerChange& Layer)
		{
			return Layer.bAdded && Layer.Layer.Surface.Sheet.has_value();
		});
		if (bCheckSheets)
		{
			const std::expected<FEffectDocument, FValidationError> Proposed = Session.Preview(false);
			if (!Proposed)
			{
				Discard();
				return Reject("invalidValue", "Unable to preview sheet changes");
			}
			for (const FEffectLayer& Layer : Proposed->Layers)
			{
				const FEffectSurface& Surface = Layer.Surface;
				if (!Surface.Sheet)
				{
					continue;
				}
				const auto Before = std::ranges::find(Session.Document().Layers, Layer.LayerId, &FEffectLayer::LayerId);
				if (Before != Session.Document().Layers.end() && Surface.Sheet == Before->Surface.Sheet &&
				    Surface.ImageId == Before->Surface.ImageId)
				{
					continue;
				}
				if (!CanUseAsset(Session, Canvas, *Surface.ImageId, &*Surface.Sheet))
				{
					Discard();
					return Reject("invalidValue", "Sheet grid must divide the image evenly");
				}
			}
		}
		States[Id] = "pending";
		Changes = Describe(Candidate);
		return {{"proposalId", Id}, {"status", "pending"}, {"differences", Changes}};
	}

	QJsonObject FProposalChannel::Call(const QString& Name, const QJsonObject& Arguments)
	{
		Expire();
		if (Name == "gee_context" && Arguments.isEmpty())
		{
			return Context(false);
		}
		if (Name == "gee_status" && Arguments.size() == 1 && !Arguments.value("proposalId").toString().isEmpty())
		{
			const QString Id = Arguments.value("proposalId").toString();
			if (!States.contains(Id))
			{
				return Reject("unknownProposal", "Unknown proposal");
			}
			return {{"status", States.value(Id)}, {"revision", static_cast<qint64>(Session.Revision())}};
		}
		if (Name == "gee_propose")
		{
			return Submit(Arguments);
		}
		const QString Mode = Arguments.value("mode").toString();
		if (Name != "gee_begin" || Arguments.size() != 1 || (Mode != "edit" && Mode != "create"))
		{
			return Invalid();
		}
		const bool bCreate = Mode == "create";
		std::vector<FAssetId> Allowed;
		for (const FEffectAsset& Asset : Session.Document().Assets)
		{
			if (Canvas.HasAsset(Asset.AssetId))
			{
				Allowed.push_back(Asset.AssetId);
			}
		}
		const std::expected<std::string, FValidationError> Id =
		    Session.BeginRequest(bCreate ? EMode::Create : EMode::Edit, std::move(Allowed));
		if (!Id)
		{
			return Id.error().Reason == "未完了の依頼があります" ? Reject("busy", "Finish the current request")
			    : Reject("invalidScope", "Create requires an empty document; edit requires a selection");
		}
		Request = *Id;
		const std::optional<QJsonArray> Versions = AssetVersions();
		if (!Versions)
		{
			Discard();
			return Reject("missingAsset", "Unable to verify the shared assets");
		}
		Assets = *Versions;
		QJsonObject Result = Context(true);
		Result["requestId"] = RequestId();
		Result["mode"] = Mode;
		if (bCreate)
		{
			QJsonArray Samples;
			for (const FEffectLayer& Preset : Presets)
			{
				FEffectLayer Layer = Preset;
				Layer.EndTimeSeconds = std::min(Layer.EndTimeSeconds, Session.Document().DurationSeconds);
				Samples.append(Element(Persistence::WriteLayerJson(Layer)));
			}
			Result["examples"] = Samples;
			Result["layerDefinitions"] = AI::ProposalSchema().value("$defs");
		}
		return Result;
	}
}
