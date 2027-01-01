#include "Edit.h"
#include "Properties.h"
#include <algorithm>
#include <array>
#include <ranges>
#include <string_view>
#include <utility>

namespace GEE::Editing
{
	using namespace Core;
	namespace
	{
		void ChangeTrack(FEffectLayer& Layer, const FTrackChange& Change, bool bUndo)
		{
			const FEffectTrack& From = bUndo ? Change.After : Change.Before;
			const FEffectTrack& To = bUndo ? Change.Before : Change.After;
			if (Change.bCreatedBase)
			{
				FEffectMotion& Motion = Layer.Motion;
				const bool bScale = To.PropertyId.starts_with("motion.scale.");
				std::optional<std::array<double, 3>>& Base = bScale ? Motion.Scale
				                                             : To.PropertyId.starts_with("motion.offset.")
				                                                 ? Motion.OffsetMeters
				                                                 : Motion.RotationDegrees;
				if (bUndo)
				{
					Base.reset();
				}
				else
				{
					Base = bScale ? std::array{1., 1., 1.} : std::array{0., 0., 0.};
				}
			}
			if (From.Keys.empty())
			{
				if (bUndo)
				{
					Layer.Tracks.insert(Layer.Tracks.begin() + Change.Index, To);
				}
				else
				{
					Layer.Tracks.push_back(To);
				}
			}
			else
			{
				const auto Found = std::ranges::find(Layer.Tracks, From.PropertyId, &FEffectTrack::PropertyId);
				if (To.Keys.empty())
				{
					Layer.Tracks.erase(Found);
				}
				else
				{
					*Found = To;
				}
			}
		}

		void Replay(FEffectDocument& Document, const FChanges& Changes, bool bUndo)
		{
			if (Changes.ImportedAsset)
			{
				if (bUndo)
				{
					Document.Assets.pop_back();
				}
				else
				{
					Document.Assets.push_back(*Changes.ImportedAsset);
				}
			}
			std::vector<FEffectLayer>& Layers = Document.Layers;
			const auto Find = [&](const FLayerId& Id) -> FEffectLayer&
			{
				return *std::ranges::find(Layers, Id, &FEffectLayer::LayerId);
			};
			if (Changes.Surface)
			{
				const FSurfaceOptions& Options = bUndo ? Changes.Surface->Before : Changes.Surface->After;
				FEffectSurface& Surface = Find(Options.Target).Surface;
				Surface.Sheet = Options.Sheet;
				Surface.Dissolve = Options.Dissolve;
			}
			if (Changes.Emission)
			{
				const FEmissionChange& Change = *Changes.Emission;
				Find(Change.After.Target).Emission = bUndo ? Change.Before : Change.After.Value;
			}
			for (const FFieldChange& Change : Changes.Fields)
			{
				Private::Assign(Find(Change.After.Target), Change.After.Property,
				                bUndo ? Change.Before : Change.After.Value);
			}
			const auto UpdateLayer = [&](const FLayerChange& Change)
			{
				const auto At = Layers.begin() + Change.Index;
				if (Change.bAdded != bUndo)
				{
					Layers.insert(At, Change.Layer);
				}
				else
				{
					Layers.erase(At);
				}
			};
			if (bUndo)
			{
				for (const FTrackChange& Change : Changes.Tracks | std::views::reverse)
				{
					ChangeTrack(Find(Change.Target), Change, true);
				}
				for (const FLayerChange& Change : Changes.Layers | std::views::reverse)
				{
					UpdateLayer(Change);
				}
			}
			else
			{
				for (const FTrackChange& Change : Changes.Tracks)
				{
					ChangeTrack(Find(Change.Target), Change, false);
				}
				for (const FLayerChange& Change : Changes.Layers)
				{
					UpdateLayer(Change);
				}
			}
			if (Changes.Order)
			{
				const auto From = Layers.begin() + (bUndo ? Changes.Order->After.Index : Changes.Order->Before);
				const auto To = Layers.begin() + (bUndo ? Changes.Order->Before : Changes.Order->After.Index);
				if (From < To)
				{
					std::rotate(From, From + 1, To + 1);
				}
				else
				{
					std::rotate(To, From, From + 1);
				}
			}
		}
	}

	FEditResult Apply(FEffectDocument& Document, const FChanges& Changes, std::span<const FLock> Locks,
	                  bool bUndo, bool bTrial)
	{
		const auto Locked = [](const FLayerId& Id)
		{
			return std::unexpected(FValidationError{Id.Value, "対象がロックされています"});
		};
		if (Changes.Surface)
		{
			const FSurfaceChange& Change = *Changes.Surface;
			for (const FLock& Lock : Locks)
			{
				if (Lock.Target == Change.After.Target &&
				    (Lock.Property.empty() || (Lock.Property.starts_with("surface.sheet.") && Change.Before.Sheet != Change.After.Sheet) ||
				     (Lock.Property.starts_with("surface.dissolve.") && Change.Before.Dissolve != Change.After.Dissolve)))
				{
					return Locked(Lock.Target);
				}
			}
		}
		if (Changes.Emission)
		{
			const FLayerId& Target = Changes.Emission->After.Target;
			for (const FLock& Lock : Locks)
			{
				if (Lock.Target == Target && (Lock.Property.empty() || Lock.Property.starts_with("emit.")))
				{
					return Locked(Target);
				}
			}
		}
		for (const FFieldChange& Field : Changes.Fields)
		{
			if (Private::IsLocked(Locks, Field.After.Target, Field.After.Property))
			{
				return Locked(Field.After.Target);
			}
		}
		for (const FTrackChange& Track : Changes.Tracks)
		{
			// 初回キーの取り消しでは基準値の全成分が消える。別軸の保護も先に確認する。
			const std::string_view Property = Track.After.PropertyId;
			if (bUndo && Track.bCreatedBase)
			{
				const std::string_view Prefix = Property.substr(0, Property.rfind('.') + 1);
				for (const FLock& Lock : Locks)
				{
					if (Lock.Target == Track.Target && Lock.Property.starts_with(Prefix))
					{
						return Locked(Track.Target);
					}
				}
			}
			if (Private::IsLocked(Locks, Track.Target, Property))
			{
				return Locked(Track.Target);
			}
		}
		for (const FLayerChange& Layer : Changes.Layers)
		{
			if (Private::IsLocked(Locks, Layer.Layer.LayerId, {}))
			{
				return Locked(Layer.Layer.LayerId);
			}
		}
		if (Changes.Order && Private::IsLocked(Locks, Changes.Order->After.Target, "order"))
		{
			return Locked(Changes.Order->After.Target);
		}
		Replay(Document, Changes, bUndo);
		// 読み込んだ旧作品を修復した場合も、Undo では元の保存値まで戻せる。
		FEditResult Result = ValidateDocument(Document, bUndo ? ETimePrecision::Stored : ETimePrecision::Evaluation);
		if (bTrial || !Result)
		{
			Replay(Document, Changes, !bUndo);
		}
		return Result;
	}
}
