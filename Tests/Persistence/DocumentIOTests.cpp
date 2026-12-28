#include "../Tests.h"
#include "DocumentIO.h"
#include "EffectLayer.h"
#define NOMINMAX
#include <Windows.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
#include <variant>

namespace GEE::Tests
{
	namespace FS = std::filesystem;

	namespace
	{
		void WriteBytes(const FS::path& Path, const std::string& Bytes)
		{
			std::ofstream File(Path, std::ios::binary);
			File.exceptions(std::ios::badbit | std::ios::failbit);
			File << Bytes;
			File.close();
		}

		std::string ReadBytes(const FS::path& Path)
		{
			std::ifstream File(Path, std::ios::binary);
			if (!File)
			{
				throw std::runtime_error("Failed to read test file");
			}
			return std::string(std::istreambuf_iterator<char>(File), {});
		}

		void TestInvalidInput(const FS::path& Path, const std::string& Input)
		{
			using namespace GEE::Persistence;
			const auto Reject =
			    [&](const char* Name, const std::string& From, const std::string& To, EDocumentError Code)
			{
				std::string Bytes = Input;
				Bytes.replace(Bytes.find(From), From.size(), To);
				WriteBytes(Path, Bytes);
				const std::expected<FLoadedDocument, FDocumentError> Result = LoadDocument(Path);
				Check(!Result && Result.error().Code == Code && ReadBytes(Path) == Bytes, Name);
			};
			Reject("IO.Version", "\"version\": 1", "\"version\": 2", EDocumentError::UnsupportedVersion);
			Reject("IO.Malformed", "{", "[", EDocumentError::Syntax);
			Reject("IO.UTF8", "sparks", "\xff", EDocumentError::Syntax);
			Reject("IO.UnknownField", "\"fps\"", "\"future\"", EDocumentError::InvalidStructure);
			Reject("IO.WrongType", "\"visible\": true", "\"visible\": 1", EDocumentError::InvalidStructure);
			Reject("IO.Duplicate", "\"seed\"", "\"seed\": 4,\"seed\"", EDocumentError::DuplicateMember);
			Reject("IO.EscapedDuplicate", "\"count\"", "\"co\\u0075nt\": 5,\"count\"",
			       EDocumentError::DuplicateMember);
			Reject("IO.IntegerOverflow", "\"count\": 24", "\"count\": 4294967296",
			       EDocumentError::InvalidStructure);
			Reject("IO.MissingRequired", "\"count\": 24,", "", EDocumentError::InvalidStructure);
			Reject("IO.WrongAlternative", "\"burst\"", "\"single\"", EDocumentError::InvalidStructure);
			Reject("IO.BadReference", "\"visible\"", "\"parent\":\"unknown\",\"visible\"",
			       EDocumentError::InvalidDocument);
			Reject("IO.UnknownEnum", "\"velocity\"", "\"other\"", EDocumentError::InvalidStructure);
			Reject("IO.InvalidId", "sparks", "Sparks", EDocumentError::InvalidDocument);
		}

		void TestVariants(const FS::path& Root, Core::FEffectDocument Document)
		{
			using namespace GEE::Core;
			using namespace GEE::Persistence;
			FEffectLayer& Layer = Document.Layers[0];
			Layer.PeriodSeconds = 0.2;
			Layer.ParentLayerId = FLayerId{"ring"};
			Layer.Emission =
			    FRateEmission{12.5, FConeRegion{1, 2}, {1, 2}, {0, 0}, EDirection::Up, EEmissionSpace::Follow};
			const std::vector<std::array<double, 3>> Points = {{0, 0, 0}, {1, 1, 1}};
			Layer.Motion.Path = Points;
			Layer.Motion.Progress = 0.5;
			Layer.Motion.Scale = {1, 2, 3};
			FEffectKey& Key = Layer.Tracks.front().Keys.front();
			Key.Interpolation = EInterpolationMode::Bezier;
			Key.Handles = std::array<std::array<double, 2>, 2>{{{0.1, 0.4}, {0.8, 0.2}}};
			const FS::path File = Root / "variants.json";
			Layer.Shape = FRibbonShape{0.2, ERibbonUV::Repeat, 1, FRibbonPath{Points, {0.1, 0.9}}};
			FSaveResult Saved = SaveDocument(Document, File).value();
			Check(LoadDocument(File).value().Document == Document, "IO.RateBezierRibbonPath");
			std::get<FRateEmission>(Layer.Emission).Region = FPlaneRegion{{2, 3}};
			Layer.Shape = FRibbonShape{0.1, ERibbonUV::Stretch, 0, FRibbonEnds{{"flash"}, {"ring"}, 0.3}};
			Saved = SaveDocument(Document, File, &Saved.Snapshot).value();
			Check(LoadDocument(File).value().Document == Document, "IO.RibbonEnds");
			std::get<FRateEmission>(Layer.Emission).Region = FCircleRegion{5};
			Layer.Shape =
			    FRibbonShape{0.1, ERibbonUV::Stretch, 0, FRibbonHistory{{"flash"}, EHistoryLimit::Seconds, 1}};
			Saved = SaveDocument(Document, File, &Saved.Snapshot).value();
			Check(LoadDocument(File).value().Document == Document, "IO.RibbonHistory");
			std::get<FRateEmission>(Layer.Emission).Region = FSphereRegion{4};
			Layer.Shape = FLineShape{ELineKind::Line, Points, 0.3, {0, 1}, 1};
			Document.Layers.back().Shape = FSolidShape{ESolidKind::Cylinder};
			Saved = SaveDocument(Document, File, &Saved.Snapshot).value();
			Check(LoadDocument(File).value().Document == Document, "IO.LineAndSolid");
		}

		void TestAssets(const FS::path& Root, Core::FEffectDocument Document)
		{
			using namespace GEE::Core;
			using namespace GEE::Persistence;
			const FS::path Folder = Root / L"作品";
			const FS::path File = Folder / "asset.json";
			FS::create_directories(Folder / "assets");
			WriteBytes(Folder / "assets/z.png", "z");
			WriteBytes(Folder / "assets/a.png", "a");
			WriteBytes(Folder / "assets/m.obj", "m");
			Document.Assets = {{{"z"}, "共有", EAssetKind::Image, "assets/z.png"},
			                   {{"a"}, "差替", EAssetKind::Image, "assets/a.png"},
			                   {{"m"}, "立体", EAssetKind::Mesh, "assets/m.obj"}};
			Document.Layers[0].Surface.ImageId = FAssetId{"z"};
			Document.Layers[1].Surface.ImageId = FAssetId{"z"};
			Document.Layers[2].Shape = FMeshShape{{"m"}};
			Document.Layers[2].Surface.MaskId = FAssetId{"a"};
			Document.Layers[2].Surface.Dissolve = FDissolveSettings{{"a"}, 0.5, 0.2, {0, 1, 1}};
			Document.Layers[0].Surface.Sheet = FSpriteSheet{4, 4, 0, 16, 24, true};
			FSaveResult Saved = SaveDocument(Document, File).value();
			FLoadedDocument Loaded = LoadDocument(File).value();
			Check(Loaded.Document.Assets[0].AssetId.Value == "a" && Document.Assets[0].AssetId.Value == "z" &&
			          Loaded.File.MissingAssets.empty(),
			      "Assets.Order");
			Document.Layers[0].Surface.ImageId = FAssetId{"a"};
			Saved = SaveDocument(Document, File, &Saved.Snapshot).value();
			const FS::path Moved = Root / L"移動";
			FS::rename(Folder, Moved);
			const FS::path MovedFile = Moved / "asset.json";
			Loaded = LoadDocument(MovedFile).value();
			Check(Loaded.Document.Layers[1].Surface.ImageId->Value == "z" &&
			          Loaded.Document.Layers[0].Surface.ImageId->Value == "a" && Loaded.File.MissingAssets.empty(),
			      "Assets.RelocateAndReplace");
			FS::remove(Moved / "assets/z.png");
			Loaded = LoadDocument(MovedFile).value();
			Check(Loaded.File.MissingAssets.size() == 1 && Loaded.File.MissingAssets[0].Layers.size() == 1 &&
			          Loaded.File.MissingAssets[0].Layers[0].Value == "ring",
			      "Assets.Missing");
			Saved = SaveDocument(Loaded.Document, MovedFile, &Loaded.File.Snapshot).value();
			Check(Saved.MissingAssets.size() == 1 && !SaveDocument(Document, Moved / "other.json"),
			      "Assets.KeepMissingReference");
			WriteBytes(Moved / "assets/z.png", "z");
			Check(LoadDocument(MovedFile).value().File.MissingAssets.empty(), "Assets.Recovery");
			FS::create_hard_link(Moved / "assets/z.png", Root / "outside.png");
			const std::expected<FLoadedDocument, FDocumentError> Linked = LoadDocument(MovedFile);
			Check(!Linked && Linked.error().Code == EDocumentError::UnsafeAsset, "Assets.ExternalHardLink");
			FS::remove(Root / "outside.png");
			Document.Layers[0].Surface.ImageId = FAssetId{"m"};
			Check(!SaveDocument(Document, MovedFile, &Saved.Snapshot), "Assets.Kind");
			Document.Layers[0].Surface.ImageId = FAssetId{"unknown"};
			Check(!SaveDocument(Document, MovedFile, &Saved.Snapshot), "Assets.Unknown");
			Document.Layers[0].Surface.ImageId = FAssetId{"a"};
			Document.Assets.front().RelativePath = "../z.png";
			Check(!SaveDocument(Document, MovedFile, &Saved.Snapshot), "Assets.Traversal");
			Document.Assets.front().RelativePath = "C:/z.png";
			Check(!SaveDocument(Document, MovedFile, &Saved.Snapshot), "Assets.Absolute");
			Document.Assets.front().RelativePath = "assets/z.png";
			Document.Assets.push_back(Document.Assets.front());
			Check(!SaveDocument(Document, MovedFile, &Saved.Snapshot), "Assets.Duplicate");
		}

		void TestSaveFailures(const FS::path& File, const Persistence::FLoadedDocument& Loaded)
		{
			using namespace GEE::Persistence;
			const FFileSnapshot& Snapshot = Loaded.File.Snapshot;
			Core::FEffectDocument Document = Loaded.Document;
			Document.DurationSeconds = -1;
			Check(!SaveDocument(Document, File, &Snapshot) && ReadBytes(File) == Snapshot.Bytes,
			      "Save.InvalidPreservesFile");
			Document = Loaded.Document;
			Document.Seed = 12;
			Check(!SaveDocument(Document, File) && ReadBytes(File) == Snapshot.Bytes, "Save.NewDoesNotOverwrite");
			Check(!SaveDocument(Document, File.parent_path() / "missing" / "test.json"), "Save.CreateFailure");
			HANDLE Lock = CreateFileW(File.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr,
			                          OPEN_EXISTING, 0, nullptr);
			if (Lock == INVALID_HANDLE_VALUE)
			{
				throw std::runtime_error("Lock failed");
			}
			const std::expected<FSaveResult, FDocumentError> Locked = SaveDocument(Document, File, &Snapshot);
			CloseHandle(Lock);
			Check(!Locked && Locked.error().Code == EDocumentError::Replacement &&
			          ReadBytes(File) == Snapshot.Bytes,
			      "Save.LockedDestination");
			const FS::file_time_type Time = FS::last_write_time(File);
			std::string External = Snapshot.Bytes;
			External.replace(External.find("sparks"), 6, "change");
			WriteBytes(File, External);
			FS::last_write_time(File, Time);
			const std::expected<FSaveResult, FDocumentError> Conflict = SaveDocument(Document, File, &Snapshot);
			Check(!Conflict && Conflict.error().Code == EDocumentError::Conflict && ReadBytes(File) == External,
			      "Save.SameSizeAndTimestampConflict");
			FS::remove(File);
			Check(!SaveDocument(Document, File, &Snapshot) && !FS::exists(File), "Save.ExternalDeletion");
		}
	}

	void TestDocumentIO(const FS::path& Root)
	{
		using namespace GEE::Core;
		using namespace GEE::Persistence;
		const FS::path File = Root / "hit.gee.json";
		FS::copy_file("docs/design/effect-data/hit.gee.json", File);
		const FLoadedDocument Hit = LoadDocument(File).value();
		Check(Hit.Document.Layers.size() == 3 && Hit.Document.Seed == 42 && Hit.Document.Name == "ヒット" &&
		          std::get<FBurstEmission>(Hit.Document.Layers.at(0).Emission).BurstCount == 24,
		      "IO.Hit");
		TestValidation(Hit.Document);
		TestInvalidInput(Root / "bad.json", Hit.File.Snapshot.Bytes);
		FEffectDocument Edited = Hit.Document;
		std::get<FBurstEmission>(Edited.Layers[0].Emission).BurstCount = 12;
		const FSaveResult Saved = SaveDocument(Edited, File, &Hit.File.Snapshot).value();
		const FLoadedDocument Loaded = LoadDocument(File).value();
		Check(Loaded.Document == Edited && Loaded.Document.Layers[1] == Hit.Document.Layers[1] &&
		          Loaded.Document.Seed == 42,
		      "IO.HitRoundTrip");
		const FSaveResult Again = SaveDocument(Loaded.Document, File, &Loaded.File.Snapshot).value();
		Check(Saved.Snapshot.Bytes == Again.Snapshot.Bytes && ReadBytes(File) == Saved.Snapshot.Bytes &&
		          Saved.Snapshot.Bytes.starts_with("{\n  \"version\"") && Saved.Snapshot.Bytes.ends_with("}\n") &&
		          !Saved.Snapshot.Bytes.contains('\r'),
		      "IO.Deterministic");
		FEffectDocument Numbers = Edited;
		Numbers.Seed = UINT32_MAX;
		Numbers.Layers[0].Transform.PositionMeters = {
		    std::nextafter(1., 2.), std::numeric_limits<double>::denorm_min(), std::numeric_limits<double>::max()};
		Numbers.Layers[1].Tracks.push_back(Edited.Layers[0].Tracks[0]);
		std::ranges::reverse(Numbers.Layers[1].Tracks);
		std::ranges::reverse(Numbers.Layers[1].Tracks.back().Keys);
		const FS::path NumericFile = Root / "numbers.json";
		Check(SaveDocument(Numbers, NumericFile).has_value(), "IO.NumericSave");
		const FLoadedDocument Numeric = LoadDocument(NumericFile).value();
		Check(Numeric.Document.Layers[0].Transform == Numbers.Layers[0].Transform &&
		          Numeric.Document.Seed == UINT32_MAX &&
		          Numeric.Document.Layers[1].Tracks[0] == Edited.Layers[1].Tracks[0] &&
		          Numbers.Layers[1].Tracks[0].PropertyId == "surface.opacity",
		      "IO.NumbersAndOrdering");
		TestVariants(Root, Edited);
		TestAssets(Root, Edited);
		TestSaveFailures(File, Loaded);
		for (const FS::directory_entry& Entry : FS::directory_iterator(Root))
		{
			if (Entry.path().extension() == ".tmp" || Entry.path().extension() == ".bak")
			{
				Check(false, "Save.TemporaryLeak");
			}
		}
	}
}
