#include "../Tests.h"
#include "DocumentValidation.h"
#include "EffectLayer.h"
#include <algorithm>
#include <array>
#include <expected>
#include <limits>
#include <string>
#include <variant>

namespace GEE::Tests
{
	void TestValidation(const Core::FEffectDocument& Hit)
	{
		using namespace GEE::Core;
		FEffectDocument Document = Hit;
		Document.Name = " 　　\t";
		Check(!ValidateDocument(Document), "Core.BlankName");
		Document.Name = Hit.Name;
		Document.Layers[0].Name = Document.Layers[1].Name;
		Document.Layers[0].ParentLayerId = Document.Layers[1].LayerId;
		std::ranges::reverse(Document.Layers);
		Check(ValidateDocument(Document).has_value() && Document.Layers.back().ParentLayerId->Value == "ring",
		      "Core.DuplicateNamesAfterReorder");
		Document.Layers[1].ParentLayerId = FLayerId{"sparks"};
		Check(!ValidateDocument(Document), "Core.ParentCycle");
		Document.Layers[1].ParentLayerId.reset();
		Document.Layers[1].Shape =
		    FRibbonShape{0.1, ERibbonUV::Stretch, 0.2, FRibbonEnds{{"flash"}, {"sparks"}, 0}};
		Document.Layers[1].Tracks.clear();
		Check(!ValidateDocument(Document), "Core.MixedRibbonParentCycle");
		Document.Layers[2].ParentLayerId.reset();
		Check(ValidateDocument(Document).has_value(), "Core.RibbonEnds");
		Document.Layers[1].Shape =
		    FRibbonShape{0.1, ERibbonUV::Stretch, 0.2, FRibbonHistory{{"missing"}, EHistoryLimit::Meters, 1}};
		const std::expected<void, FValidationError> History = ValidateDocument(Document);
		Check(!History && History.error().ReferencingLayer == Document.Layers[1].LayerId, "Core.MissingHistoryTarget");
		Document = Hit;
		Document.Layers[0].ParentLayerId = FLayerId{"missing"};
		const std::expected<void, FValidationError> Parent = ValidateDocument(Document);
		Check(!Parent && Parent.error().ReferencingLayer == Document.Layers[0].LayerId, "Core.MissingParent");
		Document = Hit;
		Document.Layers[1].LayerId = Document.Layers[0].LayerId;
		Check(!ValidateDocument(Document), "Core.DuplicateLayerId");
		Document = Hit;
		Document.Layers[0].EndTimeSeconds = Document.DurationSeconds + 1;
		const auto HasTimeError = [&](const char* Location, const char* Reason)
		{
			const std::expected<void, FValidationError> Result = ValidateDocument(Document);
			return !Result && Result.error().Location == Location && Result.error().Reason.contains(Reason);
		};
		Check(HasTimeError("/layers/0/end", "作品時間"), "Core.TimeRange");
		Document = Hit;
		Document.Layers[1].StartTimeSeconds = -1;
		Check(HasTimeError("/layers/1/start", "開始"), "Core.NegativeStart");
		Document.Layers[1].StartTimeSeconds = 0.5;
		Document.Layers[1].EndTimeSeconds = 0.5;
		Check(HasTimeError("/layers/1/end", "開始時刻より後"), "Core.EqualTimes");
		Document.Layers[1].EndTimeSeconds = 0.25;
		Check(HasTimeError("/layers/1/end", "開始時刻より後"), "Core.ReversedTimes");
		Document.Layers[1].StartTimeSeconds = 0;
		Document.Layers[1].EndTimeSeconds = Document.DurationSeconds;
		Document.Layers[1].PeriodSeconds = 0;
		Check(HasTimeError("/layers/1/period", "反復周期"), "Core.ZeroPeriod");
		Document.Layers[1].PeriodSeconds = -1;
		Check(HasTimeError("/layers/1/period", "反復周期"), "Core.NegativePeriod");
		Document.Layers[1].PeriodSeconds = 0.25;
		Check(ValidateDocument(Document).has_value(), "Core.TimeBoundaries");
		Document = Hit;
		std::get<FBurstEmission>(Document.Layers.front().Emission).LifeSeconds = {1.0, 0.5};
		Check(!ValidateDocument(Document), "Core.LifeRange");
		Document = Hit;
		Document.Layers[0].Motion.Progress = 0.5;
		Check(!ValidateDocument(Document), "Core.PathRequired");
		Document = Hit;
		Document.Layers.front().Transform.Scale[0] = std::numeric_limits<double>::infinity();
		Check(!ValidateDocument(Document), "Core.InfiniteScale");
		Document = Hit;
		FEffectTrack& Track = Document.Layers[0].Tracks[0];
		Track.Keys.back().KeyId = Track.Keys.front().KeyId;
		Check(!ValidateDocument(Document), "Core.DuplicateKeyId");
		Track = Hit.Layers[0].Tracks[0];
		Track.Keys.back().Time = Track.Keys.front().Time;
		Check(!ValidateDocument(Document), "Core.DuplicateKeyTime");
		Track = Hit.Layers[0].Tracks[0];
		Track.PropertyId = "transform.position.x";
		Check(!ValidateDocument(Document), "Core.WrongTimeAxis");
		Track.PropertyId = "surface.color.x";
		Check(!ValidateDocument(Document), "Core.WrongColorComponent");
		Track.PropertyId = "surface.color.r";
		Track.Keys.front().Interpolation = EInterpolationMode::Bezier;
		Check(!ValidateDocument(Document), "Core.MissingHandles");
		Track.Keys.front().Handles = std::array<std::array<double, 2>, 2>{{{0.6, 0.3}, {0.4, 0.1}}};
		Check(!ValidateDocument(Document), "Core.ReversedHandles");
		(*Track.Keys.front().Handles)[0][0] = 0.2;
		Check(ValidateDocument(Document).has_value(), "Core.BezierHandles");
		Document = Hit;
		FEffectTrack Start = Document.Layers[1].Tracks.front();
		Start.PropertyId = "shape.trim.start";
		FEffectTrack End = Start;
		End.PropertyId = "shape.trim.end";
		End.Keys.front().Value = 0;
		Document.Layers[1].Tracks = {Start, End};
		Check(!ValidateDocument(Document), "Core.CrossedTrim");
		Document = Hit;
		Document.Layers.clear();
		for (int Index = 0; Index < 4096; ++Index)
		{
			FEffectLayer& Layer = Document.Layers.emplace_back(Hit.Layers.back());
			Layer.LayerId.Value = "layer" + std::to_string(Index);
			if (Index)
			{
				Layer.ParentLayerId = Document.Layers[Index - 1].LayerId;
			}
		}
		Check(ValidateDocument(Document).has_value(), "Core.DeepReallocatedChain");
		Document.Layers.front().ParentLayerId = Document.Layers.back().LayerId;
		Check(!ValidateDocument(Document), "Core.DeepCycle");
	}
}
