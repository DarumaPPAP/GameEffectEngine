#include "../Tests.h"
#include "EditSession.h"
#include "yyjson.h"
#include <algorithm>
#include <array>
#include <expected>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <utility>
#include <vector>

namespace GEE::Tests
{
	using namespace Application;
	using namespace Editing;
	using namespace Core;
	using namespace Persistence;
	namespace
	{
		const FLayerId Sparks{"sparks"};
		const FLayerId Ring{"ring"};
		const FLayerId Flash{"flash"};

		std::array<FCommand, 1> Count(std::uint32_t Value)
		{
			return {FSet{Sparks, "emit.count", "count", Value}};
		}

		void TestProposal(const FLoadedDocument& Hit)
		{
			FEditSession Session(Hit);
			Session.SetLock({Ring, {}}, true).value();
			Session.Select({Sparks}).value();
			const std::vector<FProperty> Items = Properties(Session.Document().Layers[0], Session.Scope());
			const auto Field = std::ranges::find(Items, "emit.count", &FProperty::Id);
			Check(Field != Items.end() && Field->Value == FValue{24u} && Field->Minimum == 0 &&
			          Field->Maximum == UINT32_MAX && Field->Unit == "count" && Field->bEditable &&
			          !std::ranges::contains(Items, "shape.radius", &FProperty::Id),
			      "Edit.Dictionary");
			// 固定データの依頼IDはこの試験内だけで実際に発行した依頼に対応付ける。
			std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> Fixture(
			    yyjson_read_file("docs/design/ai-editing/halve.json", 0, nullptr, nullptr), yyjson_doc_free);
			yyjson_val* Root = yyjson_doc_get_root(Fixture.get());
			yyjson_val* Ops = yyjson_obj_get(Root, "operations");
			yyjson_val* Op = yyjson_arr_get_first(Ops);
			yyjson_val* Value = yyjson_obj_get(Op, "value");
			const auto Read = [&](const char* Name) -> std::string
			{
				yyjson_val* Member = yyjson_obj_get(Op, Name);
				if (!yyjson_is_str(Member))
				{
					throw std::runtime_error("固定提案の文字列が不正です");
				}
				return yyjson_get_str(Member);
			};
			if (yyjson_get_uint(yyjson_obj_get(Root, "version")) != 1 ||
			    !yyjson_equals_str(yyjson_obj_get(Root, "requestId"), "r18") || yyjson_arr_size(Ops) != 1 ||
			    Read("op") != "set" || !yyjson_is_uint(Value) || yyjson_get_uint(Value) > UINT32_MAX)
			{
				throw std::runtime_error("固定提案の構造が不正です");
			}
			const std::array<FCommand, 1> Halve{FSet{{Read("target")},
			                                         Read("property"),
			                                         Read("unit"),
			                                         static_cast<std::uint32_t>(yyjson_get_uint(Value))}};
			const std::string Id = Session.BeginRequest(EMode::Edit).value();
			Session.Propose(Id, Halve).value();
			const FFieldChange& Change = Session.Candidate(false)->Fields.at(0);
			Check(Change.Before == FValue{24u} && Change.After.Value == FValue{12u} &&
			          Change.After.Target == Sparks && Session.Document() == Hit.Document &&
			          !Session.IsDirty() && !Session.BeginRequest(EMode::Edit) && !Session.Propose(Id, Halve),
			      "Edit.HalveDiff");
			FEditSession Manual(Hit);
			Manual.Select({Sparks}).value();
			Manual.Edit(Count(12)).value();
			Check(Session.Preview(false).value() == Manual.Document(), "Edit.ManualParity");
			Session.Save().value();
			Check(LoadDocument(Hit.File.Snapshot.Path).value().Document == Hit.Document, "Edit.PendingSave");
			Session.BeginDrag().value();
			Check(!Session.Accept(Id), "Edit.Busy");
			Session.CancelDrag();
			Session.Accept(Id).value();
			FEffectDocument Expected = Hit.Document;
			std::get<FBurstEmission>(Expected.Layers[0].Emission).BurstCount = 12;
			Check(Session.Document() == Expected && Session.Revision() == 1 && Session.IsDirty(),
			      "Edit.OnlySparks");
			Session.Undo().value();
			Check(Session.Document() == Hit.Document && Session.Revision() == 2 && !Session.IsDirty(),
			      "Edit.Undo24");
			Session.Redo().value();
			Session.Save().value();
			Check(LoadDocument(Hit.File.Snapshot.Path).value().Document == Expected &&
			          Session.Revision() == 3 && !Session.IsDirty(),
			      "Edit.RedoSave12");
			Session.Undo().value();
			Check(Session.IsDirty(), "Edit.DirtyAfterUndo");
			Session.Redo().value();
			Check(!Session.IsDirty(), "Edit.CleanAfterRedo");
			Session.Select({Sparks, Flash}).value();
			const std::array<FCommand, 2> Batch{FSet{Sparks, "surface.emission", "ratio", 3.},
			                                    FSet{Flash, "visible", "bool", false}};
			const std::string Multi = Session.BeginRequest(EMode::Edit).value();
			Session.Propose(Multi, Batch).value();
			Session.Accept(Multi).value();
			Check(Session.UndoCount() == 2 && !Session.Document().Layers[2].bIsVisible &&
			          Session.Document().Layers[0].Surface.Emission == 3,
			      "Edit.Batch");
			Session.Undo().value();
			Check(Session.Document() == Expected && !Session.IsDirty(), "Edit.BatchUndo");
		}

		void TestSpatialEditing(FLoadedDocument Hit)
		{
			FEffectLayer& Layer = Hit.Document.Layers[0];
			Layer.Shape = FRibbonShape{.1, ERibbonUV::Stretch, 0, FRibbonHistory{Ring, EHistoryLimit::Seconds, .5}};
			FEditSession Session(Hit);
			Session.Select({Sparks}).value();
			const auto Set = [&](const char* Id, const char* Unit, FValue Value)
			{
				return Session.Edit(std::array<FCommand, 1>{FSet{Sparks, Id, Unit, Value}});
			};
			Check(!Set("shape.source.target", "layerId", Sparks.Value) &&
			          !Set("shape.source.limit", "limit", std::string("frames")) &&
			          !Set("shape.source.amount", "s", 1e-12) && !Session.UndoCount(), "M6.InvalidTrail");
			Check(!Session.Edit(std::array<FCommand, 2>{
			          FSet{Sparks, "shape.source.limit", "limit", std::string("meters")},
			          FSet{Sparks, "shape.source.amount", "s", 1.}}) && Session.Document() == Hit.Document,
			      "M6.UnitConflict");
			Check(Set("shape.source.limit", "limit", std::string("meters")) &&
			          !Set("shape.source.amount", "s", 1.) && Set("shape.source.amount", "m", 1.) &&
			          Session.Undo() && Session.Undo() && Session.Document() == Hit.Document, "M6.TrailUnit");
			const std::string Request = Session.BeginRequest(EMode::Edit).value();
			const std::array<FCommand, 2> Proposal{FSet{Sparks, "shape.uv", "uv", std::string("repeat")},
			                                       FSet{Sparks, "shape.fade", "ratio", .25}};
			Check(Session.Propose(Request, Proposal) && Session.Document() == Hit.Document && Session.Accept(Request) &&
			          std::get<FRibbonShape>(Session.Document().Layers.front().Shape).UV == ERibbonUV::Repeat &&
			          Session.Undo() && Session.Document() == Hit.Document, "M6.RibbonProposal");
			const std::array<FCommand, 1> Rate{FReplaceEmission{Sparks, FRateEmission{10, FPointRegion{}, {.4, .4}, {0, 1}}}};
			Session.SetLock({Sparks, "emit.count"}, true).value();
			Check(!Session.Edit(Rate), "M6.ModeLock");
			Session.SetLock({Sparks, "emit.count"}, false).value();
			Check(Session.Edit(Rate) && Set("emit.space", "space", std::string("world")) &&
			          Set("emit.rate", "perSecond", 0.) && Session.Undo() && Session.Undo() && Session.Undo() &&
			          Session.Document() == Hit.Document, "M6.ModeUndo");
		}

		void TestConflicts(const FLoadedDocument& Hit)
		{
			FEditSession Session(Hit);
			Check(!Session.BeginRequest(EMode::Edit) && !Session.BeginRequest(EMode::Create) &&
			          !Session.Select({{"missing"}}),
			      "Edit.Scope");
			Session.Select({Sparks}).value();
			const auto Halve = Count(12);
			const auto Request = [&]()
			{
				return Session.BeginRequest(EMode::Edit).value();
			};
			const std::string Old = Request();
			Session.Edit(Count(15)).value();
			Session.Undo().value();
			Check(!Session.Propose(Old, Halve) && Session.Document() == Hit.Document && Session.Revision() == 2,
			      "Edit.StaleUndo");
			const std::string Selected = Request();
			Session.Propose(Selected, Halve).value();
			Session.Select({Ring}).value();
			Session.Select({Sparks}).value();
			Check(!Session.Accept(Selected) && !Session.Candidate(false), "Edit.StaleSelection");
			const std::string Locked = Request();
			Session.SetLock({Ring, {}}, true).value();
			Check(!Session.Propose(Locked, Halve), "Edit.StaleLock");
			const std::string Discarded = Request();
			Session.Propose(Discarded, Halve).value();
			Session.Discard();
			Check(!Session.Accept(Discarded) && Session.UndoCount() == 0, "Edit.Discard");
			const std::array<FCommand, 2> Mixed{Halve[0], FSet{Ring, "shape.radius", "m", 2.}};
			Check(!Session.Edit(Mixed) && !Session.Propose(Request(), Mixed), "Edit.OutOfScope");
			Session.Select({Sparks, Ring}).value();
			Check(!Session.Edit(Mixed) && !Session.Propose(Request(), Mixed) &&
			          Session.Document() == Hit.Document,
			      "Edit.LockedBatch");
			const FLock Lock{Sparks, "emit.count"};
			Session.SetLock(Lock, true).value();
			Check(!Session.Edit(Halve) && !Session.Edit(std::array<FCommand, 1>{FRemove{Sparks}}) &&
			          !Session.Redo(),
			      "Edit.LockedProperty");
			Session.SetLock(Lock, false).value();
			Check(!Session.Edit(std::array<FCommand, 2>{Halve[0], FSet{Sparks, "end", "s", 0.1}}) &&
			          Session.Document() == Hit.Document && Session.UndoCount() == 0,
			      "Edit.Atomic");
			Check(!Session.Edit(std::array<FCommand, 1>{FSet{Sparks, "name", "text", std::string("　")}}) &&
			          !Session.Edit(std::array<FCommand, 1>{FSet{Sparks, "emit.count", "count", -1.}}) &&
			          !Session.Edit(std::array<FCommand, 1>{FSet{Sparks, "emit.count", "s", 2u}}) &&
			          !Session.Edit(std::array<FCommand, 2>{Halve[0], Halve[0]}),
			      "Edit.Input");
			Check(!Session.Propose(Request(),
			                       std::array<FCommand, 1>{FSet{Sparks, "surface.opacity", "ratio", 0.1}}) &&
			          !Session.Propose(Request(), std::array<FCommand, 1>{FMove{Sparks, 2}}),
			      "Edit.ProposalLimits");
			Session.Edit(Count(24)).value();
			Session.BeginDrag().value();
			Session.UpdateDrag(Halve).value();
			Session.CancelDrag();
			Check(!Session.CommitDrag() && Session.UndoCount() == 0 && Session.Revision() == 2 &&
			          !Session.IsDirty(),
			      "Edit.CancelNoChange");
			Session.BeginDrag().value();
			for (std::uint32_t Index = 1; Index <= 100; ++Index)
			{
				Session.UpdateDrag(Count(Index)).value();
			}
			Session.Save().value();
			Check(LoadDocument(Hit.File.Snapshot.Path).value().Document == Hit.Document &&
			          Session.Document() == Hit.Document &&
			          std::get<FBurstEmission>(Session.Preview(true).value().Layers[0].Emission).BurstCount ==
			              100,
			      "Edit.DragSave");
			Session.CommitDrag().value();
			Check(Session.UndoCount() == 1 && !Session.Redo(), "Edit.DragOneEntry");
			Session.SetLock(Lock, true).value();
			Check(!Session.Undo() && Session.UndoCount() == 1, "Edit.BlockUndo");
			Session.SetLock(Lock, false).value();
			Session.Save().value();
			Session.Undo().value();
			Session.BeginDrag().value();
			Session.UpdateDrag(Halve).value();
			Session.Edit(Count(11)).value();
			Check(!Session.CommitDrag() && Session.IsDirty() && !Session.Redo() &&
			          !Session.Save(Hit.File.Snapshot.Path.parent_path() / "absent" / "bad.json") &&
			          Session.IsDirty(),
			      "Edit.BranchAndStaleDrag");
		}

		void TestLayers(FLoadedDocument Hit)
		{
			Hit.Document.Layers[0].ParentLayerId = Ring;
			FEditSession Session(Hit);
			Session.Select({Ring}).value();
			Check(!Session.Edit(std::array<FCommand, 1>{FRemove{Ring}}) &&
			          !Session.Edit(std::array<FCommand, 1>{FSet{Ring, "parent", "layerId", Sparks.Value}}) &&
			          Session.Document() == Hit.Document,
			      "Edit.References");
			Session.Select({Ring, Sparks}).value();
			Session.SetLock({Ring, {}}, true).value();
			Session.Edit(std::array<FCommand, 1>{FDuplicate{}}).value();
			const FLayerId Copy = Session.Scope().Selection[0];
			Check(Copy != Sparks &&
			          Session.Document().Layers[0].ParentLayerId == Session.Scope().Selection[1] &&
			          Session.Document().Layers[0].Name == Session.Document().Layers[2].Name,
			      "Edit.DuplicateMap");
			Session
			    .Edit(std::array<FCommand, 3>{FSet{Copy, "name", "text", std::string("リング")},
			                                  FSet{Copy, "parent", "layerId", {}},
			                                  FSet{Copy, "emit.count", "count", 5u}})
			    .value();
			Session.Edit(std::array<FCommand, 1>{FMove{Copy, 4}}).value();
			Check(Session.Document().Layers[1] == Hit.Document.Layers[0] &&
			          Session.Document().Layers.back().LayerId == Copy &&
			          !Session.Document().Layers.back().ParentLayerId,
			      "Edit.Independent");
			Session.Edit(std::array<FCommand, 2>{FRemove{Copy}, FRemove{Session.Scope().Selection[1]}}).value();
			Check(Session.Document() == Hit.Document && Session.Scope().Selection.empty(), "Edit.Remove");
			while (Session.UndoCount())
			{
				Session.Undo().value();
			}
			Check(Session.Document() == Hit.Document, "Edit.RestoreOrder");
			const std::array<FCommand, 2> Add{FAdd{Hit.Document.Layers[0]}, FAdd{Hit.Document.Layers[1]}};
			Hit.Document.Layers.clear();
			FEditSession Empty(Hit);
			FEffectLayer Invalid = std::get<FAdd>(Add[0]).Layer;
			Invalid.ParentLayerId = {"gee_2"};
			Check(!Empty.Propose(Empty.BeginRequest(EMode::Create).value(),
			                     std::array<FCommand, 2>{FAdd{Invalid}, Add[1]}),
			      "Edit.UnresolvedTemporaryReference");
			FLoadedDocument Imported = Hit;
			Imported.Document.Layers = {std::get<FAdd>(Add[1]).Layer, std::get<FAdd>(Add[1]).Layer};
			Imported.Document.Layers[0].LayerId = {"gee_18446744073709551615"};
			Imported.Document.Layers[1].LayerId = {"gee_0"};
			FEditSession Existing(Imported);
			Existing.Select({{"gee_0"}}).value();
			Check(Existing.Edit(std::array<FCommand, 1>{FDuplicate{}}).has_value(), "Edit.ReservedIds");
			const std::string Id = Empty.BeginRequest(EMode::Create).value();
			Empty.Propose(Id, Add).value();
			Empty.Accept(Id).value();
			const FEffectDocument Created = Empty.Document();
			Empty.Undo().value();
			Empty.Redo().value();
			Check(Created.Layers[0].ParentLayerId == Created.Layers[1].LayerId && Empty.Document() == Created &&
			          Created.Layers[0].LayerId != Sparks,
			      "Edit.Create");
		}

		void TestKeys(const FLoadedDocument& Hit)
		{
			FEditSession Session(Hit);
			Session.Select({Sparks}).value();
			FPutKey Put{Sparks,
			            "surface.opacity",
			            "ratio",
			            ETimeAxis::LifeRatio,
			            {{"new"}, 0.2, 0.9, EInterpolationMode::Hold}};
			Session.Edit(std::array<FCommand, 1>{Put}).value();
			Put.Key.KeyId = Session.Document().Layers.front().Tracks[0].Keys.back().KeyId;
			Put.Key.Time = 0.8;
			Check(Put.Key.KeyId.Value != "new" && !Session.Edit(std::array<FCommand, 1>{Put}),
			      "Edit.KeyCollision");
			Put.Key.Time = 0.5;
			Put.Key.Value = 0.2;
			Session.Edit(std::array<FCommand, 1>{Put}).value();
			Check(Session.Document().Layers[0].Tracks[0].Keys.back() == Put.Key, "Edit.KeyUpdate");
			const std::array<FCommand, 3> Remove{FRemoveKey{Sparks, Put.Property, Put.Key.KeyId},
			                                     FRemoveKey{Sparks, Put.Property, {"k0"}},
			                                     FRemoveKey{Sparks, Put.Property, {"k1"}}};
			Session.Edit(Remove).value();
			Check(Session.Document().Layers[0].Tracks.empty(), "Edit.LastKey");
			while (Session.UndoCount())
			{
				Session.Undo().value();
			}
			Put.Property = "motion.offset.x";
			Put.Unit = "m";
			Session.Edit(std::array<FCommand, 1>{Put}).value();
			Check(Session.Document().Layers[0].Motion.OffsetMeters.has_value(), "Edit.KeyBase");
			Session.Undo().value();
			Check(Session.Document() == Hit.Document, "Edit.KeyUndo");
		}

		void TestBaseLock(const FLoadedDocument& Hit, const std::string& Prefix, const std::string& Unit)
		{
			FEditSession Session(Hit);
			Session.Select({Sparks}).value();
			const FPutKey Put{Sparks, Prefix + "x", Unit, ETimeAxis::LifeRatio,
			                  {{"new"}, 0.5, 2., EInterpolationMode::Linear}};
			Session.Edit(std::array<FCommand, 1>{Put}).value();
			const FEffectDocument Before = Session.Document();
			const FLock Lock{Sparks, Prefix + "y"};
			Session.SetLock(Lock, true).value();
			Check(!Session.Undo() && Session.Document() == Before && Session.UndoCount() == 1 &&
			          Session.Revision() == 1 && Session.IsDirty() && Session.Scope().Locks.size() == 1 &&
			          Session.Scope().Locks.front() == Lock, Prefix + "LockedUndo");
			Session.SetLock(Lock, false).value();
			Check(Session.Undo() && Session.Document() == Hit.Document && !Session.IsDirty() &&
			          Session.Redo() && Session.Document() == Before, Prefix + "UnlockedRedo");
		}

		void TestSaveAsAssets(const std::filesystem::path& Root, const FEffectDocument& Hit)
		{
			const std::filesystem::path Source = Root / "source";
			const std::filesystem::path Destination = Root / "destination";
			std::filesystem::create_directories(Source);
			std::filesystem::create_directories(Destination / "assets");
			const std::filesystem::path Original = Source / "first.json";
			const std::filesystem::path Alternate = Destination / "second.json";
			const FEffectAsset Image{{"image"}, "画像", EAssetKind::Image, "assets/image.png"};
			FEditSession Session({Hit, SaveDocument(Hit, Original).value()});
			Session.Select({Sparks}).value();
			std::ofstream(Source / "input.png") << "abc";
			Session.ImportImage(Image, Source / "input.png").value();
			const FEffectDocument Imported = Session.Document();
			std::ofstream(Destination / Image.RelativePath) << "abd";
			const std::expected<void, FDocumentError> Different = Session.Save(Alternate);
			Check(!Different && Different.error().Code == EDocumentError::SaveAsAssetMismatch &&
			          Different.error().Location == Image.RelativePath && !std::filesystem::exists(Alternate) &&
			          Session.FilePath() == Original && Session.IsDirty() && Session.Document() == Imported, "Edit.SaveAsRejectsDifferentAsset");
			Session.Undo().value();
			std::filesystem::remove(Destination / Image.RelativePath);
			const std::expected<void, FDocumentError> Missing = Session.Save(Alternate);
			Check(!Missing && Missing.error().Code == EDocumentError::SaveAsAssetMismatch &&
			          Missing.error().Location == Image.RelativePath && Session.FilePath() == Original &&
			          !Session.IsDirty() && Session.Document() == Hit, "Edit.SaveAsPreservesPendingImport");
			std::filesystem::copy_file(Source / Image.RelativePath, Destination / Image.RelativePath);
			Check(Session.Save(Alternate) && Session.Redo() && Session.Document() == Imported && Session.Save() &&
			          LoadDocument(Alternate).value().Document == Imported, "Edit.SaveAsRedoRoundTrip");
			Check(Session.Save(Source / "third.json") && Session.Save(Source / "fourth.json"),
			      "Edit.SaveAsMatchingAssets");
		}

		void TestAssignment(const std::filesystem::path& Root, FEffectDocument Hit)
		{
			const std::filesystem::path Folder = Root / "assign";
			std::filesystem::create_directories(Folder / "assets");
			std::ofstream(Folder / "assets/a.png") << "a";
			std::ofstream(Folder / "assets/b.png") << "b";
			Hit.Assets = {{{"a"}, "a", EAssetKind::Image, "assets/a.png"},
			              {{"b"}, "b", EAssetKind::Image, "assets/b.png"}};
			Hit.Layers[0].Surface.ImageId = {"a"};
			Hit.Layers[1].Surface.ImageId = {"a"};
			FEditSession Session({Hit, SaveDocument(Hit, Folder / "hit.json").value()});
			Session.Select({Sparks}).value();
			const std::array<FCommand, 1> Change{FSet{Sparks, "surface.image", "assetId", std::string("b")}};
			Check(!Session.Propose(Session.BeginRequest(EMode::Edit).value(), Change), "Edit.AssetPermission");
			const std::string Id = Session.BeginRequest(EMode::Edit, {{"b"}}).value();
			Session.Propose(Id, Change).value();
			std::filesystem::remove(Folder / "assets/b.png");
			Check(!Session.Accept(Id) && Session.Document() == Hit, "Edit.AssetExpired");
			std::ofstream(Folder / "assets/b.png") << "b";
			Session.Edit(Change).value();
			Check(Session.Document().Layers[0].Surface.ImageId->Value == "b" &&
			          Session.Document().Layers[1] == Hit.Layers[1],
			      "Edit.Asset");
			const FEffectDocument Before = Session.Document();
			const FEffectAsset Image{{"imported"}, "画像", EAssetKind::Image, "assets/imported.png"};
			Session.SetLock({Sparks, {}}, true).value();
			Check(!Session.ImportImage(Image, Folder / "assets/a.png") &&
			          !std::filesystem::exists(Folder / Image.RelativePath), "Edit.ImportLock");
			Session.SetLock({Sparks, {}}, false).value();
			Session.ImportImage(Image, Folder / "assets/a.png").value();
			Check(Session.Document().Layers[0].Surface.ImageId == Image.AssetId &&
			          Session.Document().Layers[1] == Before.Layers[1], "Edit.ImportSelection");
			Session.Undo().value();
			Check(Session.Document() == Before && std::filesystem::exists(Folder / Image.RelativePath) &&
			          !Session.ImportImage(Image, Folder / "assets/b.png"), "Edit.ImportUndo");
			Session.Redo().value();
			Session.Save().value();
			Check(LoadDocument(Session.FilePath())->Document == Session.Document(), "Edit.ImportRoundTrip");

			const FSpriteSheet Sheet{4, 2, 1, 7, 8, true};
			const FDissolveSettings Dissolve{{"a"}, .25, .1, {1, .5, 0}};
			const std::array<FCommand, 1> Enable{FSurfaceOptions{Sparks, Sheet, Dissolve}};
			Session.Edit(Enable).value();
			Session.SetLock({Sparks, "surface.dissolve.threshold"}, true).value();
			Check(!Session.Undo() && Session.Document().Layers[0].Surface.Dissolve == Dissolve, "Edit.DissolveLock");
			Session.SetLock({Sparks, "surface.dissolve.threshold"}, false).value();
			const std::array<FCommand, 1> Overflow{FSet{Sparks, "surface.sheet.count", "count", 8u}};
			Check(!Session.Edit(Overflow) && Session.Document().Layers[0].Surface.Sheet == Sheet, "Edit.SheetOverflow");
			const std::array<FCommand, 3> PropertiesEdit{
			    FSet{Sparks, "surface.sheet.fps", "fps", 16.},
			    FSet{Sparks, "surface.dissolve.edgeColor.b", "ratio", .75},
			    FSet{Sparks, "surface.uvSpin", "deg/s", -30.}};
			const std::string Request = Session.BeginRequest(EMode::Edit).value();
			Session.Propose(Request, PropertiesEdit).value();
			Session.Accept(Request).value();
			const FEffectSurface& Surface = Session.Document().Layers[0].Surface;
			Check(Surface.Sheet->FramesPerSecond == 16 && Surface.Dissolve->EdgeColor[2] == .75 &&
			          Surface.UVSpin == -30 && Session.Document().Layers[1] == Hit.Layers[1], "Edit.SurfaceProposal");
			Session.Undo().value();
			Session.Undo().value();
			Check(!Session.Document().Layers[0].Surface.Sheet && !Session.Document().Layers[0].Surface.Dissolve,
			      "Edit.SurfaceUndo");
			Session.Redo().value();
			const FEffectAsset Mask{{"mask"}, "マスク", EAssetKind::Image, "assets/mask.png"};
			Session.ImportImage(Mask, Folder / "assets/a.png", EImageSlot::Mask).value();
			const FEffectDocument WithMask = Session.Document();
			const FEffectAsset Mesh{{"fragment"}, "破片", EAssetKind::Mesh, "assets/fragment.obj"};
			std::ofstream(Folder / "source.obj") << "o fragment";
			FEffectLayer Fragment = Hit.Layers[0];
			Fragment.LayerId = {"fragment-layer"};
			Fragment.Tracks.clear();
			Session.ImportMesh(Mesh, Folder / "source.obj", Fragment).value();
			Session.Undo().value();
			Check(Session.Document() == WithMask, "Edit.MeshUndo");
			Session.Redo().value();
			std::filesystem::rename(Folder / Mesh.RelativePath, Folder / "hold.obj");
			const std::expected<std::vector<FMissingAsset>, FDocumentError> Missing = Session.InspectAssets();
			Check(Missing && Missing->size() == 1 && Missing->front().AssetId == Mesh.AssetId &&
			          Missing->front().Layers.size() == 1 &&
			          Missing->front().Layers.front() == Session.Document().Layers.front().LayerId,
			      "Edit.UnsavedMeshMissing");
			Check(!Session.Save() && Session.IsDirty(), "Edit.UnsavedMeshBlocksSave");
			std::filesystem::rename(Folder / "hold.obj", Folder / Mesh.RelativePath);
			Session.Save().value();
			const std::filesystem::path Moved = Root / "moved-materials";
			std::filesystem::rename(Folder, Moved);
			const std::filesystem::path Project = Moved / "hit.json";
			std::filesystem::rename(Moved / Mesh.RelativePath, Moved / "hold.obj");
			const FLoadedDocument Incomplete = LoadDocument(Project).value();
			Check(Incomplete.File.MissingAssets.size() == 1 && Incomplete.File.MissingAssets.front().AssetId == Mesh.AssetId &&
			          Incomplete.Document.Layers[1].Surface.MaskId == Mask.AssetId, "Edit.MovedMissingMesh");
			std::filesystem::rename(Moved / "hold.obj", Moved / Mesh.RelativePath);
			const FLoadedDocument Restored = LoadDocument(Project).value();
			Check(Restored.File.MissingAssets.empty() && Restored.Document.Layers == Session.Document().Layers,
			      "Edit.MovedRestoredMesh");
		}
	}
	void TestEditing(const std::filesystem::path& Root)
	{
		const std::filesystem::path File = Root / "edit.json";
		std::filesystem::copy_file("docs/design/effect-data/hit.gee.json", File);
		const FLoadedDocument Hit = LoadDocument(File).value();
		TestSpatialEditing(Hit);
		TestConflicts(Hit);
		std::filesystem::copy_file("docs/design/effect-data/hit.gee.json", File,
		                           std::filesystem::copy_options::overwrite_existing);
		TestProposal(LoadDocument(File).value());
		TestLayers(Hit);
		TestKeys(Hit);
		TestBaseLock(Hit, "motion.offset.", "m");
		TestBaseLock(Hit, "motion.rotation.", "deg");
		TestBaseLock(Hit, "motion.scale.", "ratio");
		TestSaveAsAssets(Root, Hit.Document);
		TestAssignment(Root, Hit.Document);
	}
}
