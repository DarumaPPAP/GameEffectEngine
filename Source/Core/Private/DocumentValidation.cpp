#include "DocumentValidation.h"
#include "EffectDocument.h"
#include "ReferenceResolution.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace GEE::Core
{
	namespace
	{
		bool IsFinite(double Value)
		{
			return std::isfinite(Value);
		}

		bool IsPositive(double Value)
		{
			return IsFinite(Value) && Value > 0;
		}

		bool IsNonNegative(double Value)
		{
			return IsFinite(Value) && Value >= 0;
		}

		bool IsRatio(double Value)
		{
			return Value >= 0 && Value <= 1;
		}

		bool IsValidTrim(const std::array<double, 2>& Trim)
		{
			return Trim[0] >= 0 && Trim[0] <= Trim[1] && Trim[1] <= 1;
		}

		bool HasValidPoints(const std::vector<std::array<double, 3>>& Points)
		{
			return Points.size() >= 2 && std::ranges::all_of(Points,
			                                                 [](const std::array<double, 3>& Point)
			                                                 {
				                                                 return std::ranges::all_of(Point, IsFinite);
			                                                 });
		}

		bool IsValidRegion(const FEmissionRegion& Region)
		{
			if (const FCircleRegion* Circle = std::get_if<FCircleRegion>(&Region))
			{
				return IsPositive(Circle->RadiusMeters);
			}
			if (const FSphereRegion* Sphere = std::get_if<FSphereRegion>(&Region))
			{
				return IsPositive(Sphere->RadiusMeters);
			}
			if (const FPlaneRegion* Plane = std::get_if<FPlaneRegion>(&Region))
			{
				return std::ranges::all_of(Plane->ExtentMeters, IsPositive);
			}
			if (const FConeRegion* Cone = std::get_if<FConeRegion>(&Region))
			{
				return IsPositive(Cone->RadiusMeters) && IsPositive(Cone->HeightMeters);
			}
			return std::holds_alternative<FPointRegion>(Region);
		}

		template <typename TEmission> bool HasValidRanges(const TEmission& Emission)
		{
			return (Emission.Direction == EDirection::Up || Emission.Direction == EDirection::Radial) &&
			       (Emission.Space == EEmissionSpace::Follow || Emission.Space == EEmissionSpace::World) &&
			       IsPositive(Emission.LifeSeconds[0]) && Emission.LifeSeconds[0] <= Emission.LifeSeconds[1] &&
			       IsFinite(Emission.LifeSeconds[1]) && IsNonNegative(Emission.SpeedMetersPerSecond[0]) &&
			       Emission.SpeedMetersPerSecond[0] <= Emission.SpeedMetersPerSecond[1] &&
			       IsFinite(Emission.SpeedMetersPerSecond[1]) && IsValidRegion(Emission.Region);
		}

		bool IsValidEmission(const FEmission& Emission)
		{
			if (const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Emission))
			{
				return HasValidRanges(*Burst);
			}
			if (const FRateEmission* Rate = std::get_if<FRateEmission>(&Emission))
			{
				return IsNonNegative(Rate->ParticlesPerSecond) && HasValidRanges(*Rate);
			}
			return std::holds_alternative<FSingleEmission>(Emission);
		}

		bool IsValidMotion(const FEffectMotion& Motion)
		{
			return std::ranges::all_of(Motion.Acceleration, IsFinite) && IsNonNegative(Motion.Drag) &&
			       std::ranges::all_of(Motion.SpinDegreesPerSecond, IsFinite) &&
			       IsNonNegative(Motion.AmplitudeMeters) && IsNonNegative(Motion.FrequencyHz) &&
			       (!Motion.OffsetMeters || std::ranges::all_of(*Motion.OffsetMeters, IsFinite)) &&
			       (!Motion.RotationDegrees || std::ranges::all_of(*Motion.RotationDegrees, IsFinite)) &&
			       (!Motion.Scale || std::ranges::all_of(*Motion.Scale, IsPositive)) &&
			       Motion.Path.has_value() == Motion.Progress.has_value() &&
			       (!Motion.Path || (HasValidPoints(*Motion.Path) && IsRatio(*Motion.Progress)));
		}

		bool IsValidShape(const FEffectShape& Shape)
		{
			if (const FArcShape* Arc = std::get_if<FArcShape>(&Shape))
			{
				return IsPositive(Arc->RadiusMeters) && IsPositive(Arc->WidthMeters) &&
				       IsPositive(Arc->AngleDegrees) && Arc->AngleDegrees <= 360 && IsValidTrim(Arc->Trim) &&
				       Arc->Copies > 0;
			}
			if (const FLineShape* Line = std::get_if<FLineShape>(&Shape))
			{
				return HasValidPoints(Line->Points) &&
				       (Line->Kind != ELineKind::Line || Line->Points.size() == 2) &&
				       IsPositive(Line->WidthMeters) && IsValidTrim(Line->Trim) && Line->Copies > 0;
			}
			if (const FPlaneShape* Plane = std::get_if<FPlaneShape>(&Shape))
			{
				return IsPositive(Plane->Stretch);
			}
			if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Shape))
			{
				if (!IsPositive(Ribbon->WidthMeters) || !IsRatio(Ribbon->Fade) ||
				    (Ribbon->UV != ERibbonUV::Stretch && Ribbon->UV != ERibbonUV::Repeat))
				{
					return false;
				}
				if (const FRibbonPath* Path = std::get_if<FRibbonPath>(&Ribbon->Source))
				{
					return HasValidPoints(Path->Points) && IsValidTrim(Path->Trim);
				}
				if (const FRibbonEnds* Ends = std::get_if<FRibbonEnds>(&Ribbon->Source))
				{
					return IsNonNegative(Ends->JitterMeters);
				}
				const FRibbonHistory& History = std::get<FRibbonHistory>(Ribbon->Source);
				return (History.Limit == EHistoryLimit::Seconds || History.Limit == EHistoryLimit::Meters) &&
				       IsPositive(History.Amount);
			}
			if (const FSolidShape* Solid = std::get_if<FSolidShape>(&Shape))
			{
				return Solid->Kind >= ESolidKind::Sphere && Solid->Kind <= ESolidKind::Cone;
			}
			return std::holds_alternative<FMeshShape>(Shape);
		}

		bool IsValidSurface(const FEffectSurface& Surface)
		{
			if (Surface.Sheet)
			{
				const FSpriteSheet& Sheet = *Surface.Sheet;
				if (!Surface.ImageId || !IsPositive(Sheet.FramesPerSecond) || !Sheet.FrameCount ||
				    std::uint64_t(Sheet.StartFrameIndex) + Sheet.FrameCount >
				        std::uint64_t(Sheet.Columns) * Sheet.Rows)
				{
					return false;
				}
			}
			if (Surface.Dissolve)
			{
				const FDissolveSettings& Dissolve = *Surface.Dissolve;
				if (!IsRatio(Dissolve.Threshold) || !IsRatio(Dissolve.Edge) ||
				    !std::ranges::all_of(Dissolve.EdgeColor, IsRatio))
				{
					return false;
				}
			}
			return std::ranges::all_of(Surface.Color, IsRatio) && IsRatio(Surface.Opacity) &&
			       IsNonNegative(Surface.Emission) && std::ranges::all_of(Surface.UVSpeed, IsFinite) &&
			       IsFinite(Surface.UVSpin);
		}

		bool IsComponent(std::string_view Property, std::string_view Prefix, std::string_view Components = "xyz")
		{
			return Property.size() == Prefix.size() + 1 && Property.starts_with(Prefix) &&
			       Components.find(Property.back()) != std::string_view::npos;
		}

		bool IsAllowedValue(const FEffectLayer& Layer, const FEffectTrack& Track, double Value)
		{
			const std::string& Id = Track.PropertyId;
			if (!IsFinite(Value))
			{
				return false;
			}
			if (Track.TimeAxis == ETimeAxis::Seconds)
			{
				if (IsComponent(Id, "transform.position.") || IsComponent(Id, "transform.rotation."))
				{
					return true;
				}
				if (IsComponent(Id, "transform.scale."))
				{
					return IsPositive(Value);
				}
			}
			if (Track.TimeAxis == ETimeAxis::LifeRatio)
			{
				if (IsComponent(Id, "motion.offset."))
				{
					return Layer.Motion.OffsetMeters.has_value();
				}
				if (IsComponent(Id, "motion.rotation."))
				{
					return Layer.Motion.RotationDegrees.has_value();
				}
				if (IsComponent(Id, "motion.scale."))
				{
					return Layer.Motion.Scale && IsPositive(Value);
				}
			}
			if (Id == "surface.opacity" || IsComponent(Id, "surface.color.", "rgb"))
			{
				return IsRatio(Value);
			}
			if (Id == "surface.emission")
			{
				return IsNonNegative(Value);
			}
			if (Id == "surface.dissolve.threshold")
			{
				return Layer.Surface.Dissolve && IsRatio(Value);
			}
			if (Id == "motion.progress")
			{
				return Layer.Motion.Progress && IsRatio(Value);
			}
			const bool bIsArc = std::holds_alternative<FArcShape>(Layer.Shape);
			if (Id == "shape.radius")
			{
				return bIsArc && IsPositive(Value);
			}
			if (Id == "shape.angle")
			{
				return bIsArc && IsPositive(Value) && Value <= 360;
			}
			if (Id == "shape.width")
			{
				return (bIsArc || std::holds_alternative<FLineShape>(Layer.Shape) ||
				        std::holds_alternative<FRibbonShape>(Layer.Shape)) &&
				       IsPositive(Value);
			}
			return false;
		}

		using FOrderedKeys = std::vector<const FEffectKey*>;

		// 左右のキーと制御点が同じ時間軸で交差しないことを確認する。片側の定数は各点で比較する。
		bool HasOrderedTrim(const FOrderedKeys& Starts, const FOrderedKeys& Ends,
		                    const std::array<double, 2>& Trim)
		{
			if (!Starts.empty() && !Ends.empty() && Starts.size() != Ends.size())
			{
				return false;
			}
			for (std::size_t Index = 0; Index < std::max(Starts.size(), Ends.size()); ++Index)
			{
				const FEffectKey* Start = Starts.empty() ? nullptr : Starts[Index];
				const FEffectKey* End = Ends.empty() ? nullptr : Ends[Index];
				if (Start && End && (Start->Time != End->Time || Start->Interpolation != End->Interpolation))
				{
					return false;
				}
				if ((Start ? Start->Value : Trim[0]) > (End ? End->Value : Trim[1]))
				{
					return false;
				}
				if ((Start && Start->Handles) || (End && End->Handles))
				{
					for (std::size_t Handle = 0; Handle < 2; ++Handle)
					{
						if (Start && End && (*Start->Handles)[Handle][0] != (*End->Handles)[Handle][0])
						{
							return false;
						}
						if ((Start ? (*Start->Handles)[Handle][1] : Trim[0]) >
						    (End ? (*End->Handles)[Handle][1] : Trim[1]))
						{
							return false;
						}
					}
				}
			}
			return true;
		}

		bool HasValidTracks(const FEffectLayer& Layer, double DurationSeconds, ETimePrecision Precision)
		{
			std::unordered_set<std::string> Properties;
			FOrderedKeys Starts;
			FOrderedKeys Ends;
			std::optional<ETimeAxis> TrimAxis;
			const std::array<double, 2>* Trim = nullptr;
			std::string Prefix = "shape.trim.";
			if (const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape))
			{
				Trim = &Arc->Trim;
			}
			if (const FLineShape* Line = std::get_if<FLineShape>(&Layer.Shape))
			{
				Trim = &Line->Trim;
			}
			if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
			{
				if (const FRibbonPath* Path = std::get_if<FRibbonPath>(&Ribbon->Source))
				{
					Trim = &Path->Trim;
					Prefix = "shape.source.trim.";
				}
			}
			for (const FEffectTrack& Track : Layer.Tracks)
			{
				if (Track.Keys.empty() || !Properties.insert(Track.PropertyId).second)
				{
					return false;
				}
				const bool bIsStart = Trim && Track.PropertyId == Prefix + "start";
				const bool bIsEnd = Trim && Track.PropertyId == Prefix + "end";
				const auto IsAllowed = [&](double Value)
				{
					return bIsStart || bIsEnd ? IsRatio(Value) : IsAllowedValue(Layer, Track, Value);
				};
				std::unordered_set<std::string> Ids;
				std::unordered_set<double> Times;
				for (const FEffectKey& Key : Track.Keys)
				{
					const double Time = Precision == ETimePrecision::Evaluation
					                        ? static_cast<double>(Ticks(Key.Time)) : Key.Time;
					if (Time < 0 || !Private::IsValidId(Key.KeyId.Value) || !Ids.insert(Key.KeyId.Value).second ||
					    !IsNonNegative(Key.Time) ||
					    Key.Time > (Track.TimeAxis == ETimeAxis::Seconds ? DurationSeconds : 1.0) ||
					    !Times.insert(Time).second || !IsAllowed(Key.Value) ||
					    (Key.Interpolation == EInterpolationMode::Bezier) != Key.Handles.has_value())
					{
						return false;
					}
					if (Key.Handles)
					{
						const std::array<double, 2>& First = Key.Handles->front();
						const std::array<double, 2>& Last = Key.Handles->back();
						if (!IsRatio(First[0]) || !IsRatio(Last[0]) || First[0] > Last[0] ||
						    !IsAllowed(First[1]) || !IsAllowed(Last[1]))
						{
							return false;
						}
					}
				}
				if (bIsStart || bIsEnd)
				{
					if (TrimAxis && *TrimAxis != Track.TimeAxis)
					{
						return false;
					}
					TrimAxis = Track.TimeAxis;
					FOrderedKeys& Ordered = bIsStart ? Starts : Ends;
					for (const FEffectKey& Key : Track.Keys)
					{
						Ordered.push_back(&Key);
					}
					std::ranges::sort(Ordered, {}, &FEffectKey::Time);
				}
			}
			return !Trim || HasOrderedTrim(Starts, Ends, *Trim);
		}
	}

	std::expected<void, FValidationError> ValidateDocument(const FEffectDocument& Document,
	                                                       ETimePrecision Precision)
	{
		if (Document.FormatVersion != 1)
		{
			return std::unexpected(FValidationError{"/version", "未対応の形式版です"});
		}
		if (!IsPositive(Document.DurationSeconds) || !Document.FramesPerSecond || !Document.Resolution[0] ||
		    !Document.Resolution[1])
		{
			return std::unexpected(FValidationError{"/", "再生時間・フレームレート・解像度は正の値が必要です"});
		}
		if (Precision == ETimePrecision::Evaluation && Ticks(Document.DurationSeconds) <= 0)
		{
			return std::unexpected(FValidationError{"/duration", "作品時間をナノ秒で表せません"});
		}
		std::expected<void, FValidationError> References = Private::ResolveReferences(Document);
		if (!References)
		{
			return References;
		}
		for (std::size_t Index = 0; Index < Document.Layers.size(); ++Index)
		{
			const FEffectLayer& Layer = Document.Layers[Index];
			const auto Failure = [&](const char* Field, const char* Reason = "値域または項目の組み合わせが不正です")
			{
				return std::unexpected(
				    FValidationError{"/layers/" + std::to_string(Index) + Field,
				                     std::string(Reason) + ": " + Layer.LayerId.Value});
			};
			if (!IsNonNegative(Layer.StartTimeSeconds))
			{
				return Failure("/start", "開始時刻には0以上の有限値が必要です");
			}
			if (!IsFinite(Layer.EndTimeSeconds) || Layer.EndTimeSeconds > Document.DurationSeconds)
			{
				return Failure("/end", "終了時刻には作品時間を超えない有限値が必要です");
			}
			if (Layer.EndTimeSeconds <= Layer.StartTimeSeconds)
			{
				return Failure("/end", "終了時刻は開始時刻より後に設定してください");
			}
			if (Layer.PeriodSeconds && !IsPositive(*Layer.PeriodSeconds))
			{
				return Failure("/period", "反復周期には正の有限値が必要です");
			}
			if (!std::ranges::all_of(Layer.Transform.PositionMeters, IsFinite) ||
			    !std::ranges::all_of(Layer.Transform.RotationDegrees, IsFinite) ||
			    !std::ranges::all_of(Layer.Transform.Scale, IsPositive))
			{
				return Failure("/transform");
			}
			if (!IsValidEmission(Layer.Emission))
			{
				return Failure("/emit");
			}
			if (Precision == ETimePrecision::Evaluation)
			{
				if (Ticks(Layer.EndTimeSeconds) <= Ticks(Layer.StartTimeSeconds) ||
				    (Layer.PeriodSeconds && Ticks(*Layer.PeriodSeconds) <= 0))
				{
					return Failure("/start", "発生区間または周期をナノ秒で区別できません");
				}
				if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
				{
					const FRibbonHistory* History = std::get_if<FRibbonHistory>(&Ribbon->Source);
					if (History && History->Limit == EHistoryLimit::Seconds && Ticks(History->Amount) <= 0)
					{
						return Failure("/shape/source/amount", "履歴の秒数が表現範囲外です");
					}
				}
				const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Layer.Emission);
				const FRateEmission* Rate = std::get_if<FRateEmission>(&Layer.Emission);
				if (Burst || Rate)
				{
					const std::array<double, 2>& Life = Burst ? Burst->LifeSeconds : Rate->LifeSeconds;
					if (Ticks(Life[0]) <= 0 || Ticks(Life[1]) <= 0 ||
					    (Rate && Rate->ParticlesPerSecond > TicksPerSecond))
					{
						return Failure("/emit", "寿命または発生間隔が表現範囲外です");
					}
				}
			}
			if (!IsValidMotion(Layer.Motion))
			{
				return Failure("/motion");
			}
			if (!IsValidShape(Layer.Shape))
			{
				return Failure("/shape");
			}
			if (!IsValidSurface(Layer.Surface))
			{
				return Failure("/surface");
			}
			if (!HasValidTracks(Layer, Document.DurationSeconds, Precision))
			{
				return Failure("/tracks");
			}
		}
		return {};
	}
}
