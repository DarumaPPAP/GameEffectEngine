#include "Properties.h"
#include <algorithm>
#include <array>
#include <limits>
#include <type_traits>
#include <utility>

namespace GEE::Editing
{
	namespace Private
	{
		using namespace Core;

		bool IsLocked(std::span<const FLock> Locks, const FLayerId& Target, std::string_view Property)
		{
			return std::ranges::any_of(Locks,
			                           [&](const FLock& Lock)
			                           {
				                           return Lock.Target == Target &&
				                                  (Property.empty() || Lock.Property.empty() ||
				                                   Property == Lock.Property ||
				                                   (Property == "shape.source.limit" && Lock.Property == "shape.source.amount"));
			                           });
		}

		// 読み取りと書き込みで同じ対応表を使う。参照を差分や辞書に持ち出さない。
		template <typename TLayer, typename TVisit> void VisitProperties(TLayer& Layer, TVisit Visit)
		{
			constexpr double MaxCount = std::numeric_limits<std::uint32_t>::max();
			const auto Vector = [&](std::array<std::string_view, 3> Ids, std::string_view Unit, auto& Values,
			                        bool bPositive = false)
			{
				for (std::size_t Index = 0; Index < 3; ++Index)
				{
					Visit(Ids[Index], Unit, Values[Index], bPositive ? std::optional<double>(0) : std::nullopt,
					      std::nullopt, bPositive);
				}
			};
			Visit("name", "text", Layer.Name);
			Visit("visible", "bool", Layer.bIsVisible);
			Visit("parent", "layerId", Layer.ParentLayerId);
			Visit("start", "s", Layer.StartTimeSeconds, 0);
			Visit("end", "s", Layer.EndTimeSeconds, 0, std::nullopt, true);
			Visit("period", "s", Layer.PeriodSeconds, 0, std::nullopt, true);
			Vector({"transform.position.x", "transform.position.y", "transform.position.z"}, "m",
			       Layer.Transform.PositionMeters);
			Vector({"transform.rotation.x", "transform.rotation.y", "transform.rotation.z"}, "deg",
			       Layer.Transform.RotationDegrees);
			Vector({"transform.scale.x", "transform.scale.y", "transform.scale.z"}, "ratio",
			       Layer.Transform.Scale, true);
			const auto Emission = [&](auto& Emit)
			{
				Visit("emit.space", "space", Emit.Space);
				Visit("emit.direction", "direction", Emit.Direction);
				Visit("emit.life.min", "s", Emit.LifeSeconds[0], 0, std::nullopt, true);
				Visit("emit.life.max", "s", Emit.LifeSeconds[1], 0, std::nullopt, true);
				Visit("emit.speed.min", "m/s", Emit.SpeedMetersPerSecond[0], 0);
				Visit("emit.speed.max", "m/s", Emit.SpeedMetersPerSecond[1], 0);
			};
			if (auto* Burst = std::get_if<FBurstEmission>(&Layer.Emission))
			{
				Visit("emit.count", "count", Burst->BurstCount, 0, MaxCount);
				Emission(*Burst);
			}
			if (auto* Rate = std::get_if<FRateEmission>(&Layer.Emission))
			{
				Visit("emit.rate", "perSecond", Rate->ParticlesPerSecond, 0);
				Emission(*Rate);
			}
			Vector({"motion.acceleration.x", "motion.acceleration.y", "motion.acceleration.z"}, "m/s²",
			       Layer.Motion.Acceleration);
			Vector({"motion.spin.x", "motion.spin.y", "motion.spin.z"}, "deg/s",
			       Layer.Motion.SpinDegreesPerSecond);
			Visit("motion.drag", "1/s", Layer.Motion.Drag, 0);
			Visit("motion.amplitude", "m", Layer.Motion.AmplitudeMeters, 0);
			Visit("motion.frequency", "Hz", Layer.Motion.FrequencyHz, 0);
			if (Layer.Motion.Progress)
			{
				Visit("motion.progress", "ratio", *Layer.Motion.Progress, 0, 1);
			}
			if (Layer.Motion.OffsetMeters)
			{
				Vector({"motion.offset.x", "motion.offset.y", "motion.offset.z"}, "m",
				       *Layer.Motion.OffsetMeters);
			}
			if (Layer.Motion.RotationDegrees)
			{
				Vector({"motion.rotation.x", "motion.rotation.y", "motion.rotation.z"}, "deg",
				       *Layer.Motion.RotationDegrees);
			}
			if (Layer.Motion.Scale)
			{
				Vector({"motion.scale.x", "motion.scale.y", "motion.scale.z"}, "ratio", *Layer.Motion.Scale,
				       true);
			}
			const auto Figure = [&](auto& Shape)
			{
				Visit("shape.width", "m", Shape.WidthMeters, 0, std::nullopt, true);
				Visit("shape.copies", "count", Shape.Copies, 1, MaxCount);
				Visit("shape.trim.start", "ratio", Shape.Trim[0], 0, 1);
				Visit("shape.trim.end", "ratio", Shape.Trim[1], 0, 1);
			};
			if (auto* Arc = std::get_if<FArcShape>(&Layer.Shape))
			{
				Figure(*Arc);
				Visit("shape.radius", "m", Arc->RadiusMeters, 0, std::nullopt, true);
				Visit("shape.angle", "deg", Arc->AngleDegrees, 0, 360, true);
			}
			if (auto* Line = std::get_if<FLineShape>(&Layer.Shape))
			{
				Figure(*Line);
			}
			if (auto* Plane = std::get_if<FPlaneShape>(&Layer.Shape))
			{
				Visit("shape.facing", "facing", Plane->Facing);
				Visit("shape.stretch", "ratio", Plane->Stretch, 0, std::nullopt, true);
			}
			if (auto* Mesh = std::get_if<FMeshShape>(&Layer.Shape))
			{
				Visit("shape.asset", "assetId", Mesh->AssetId.Value);
			}
			if (auto* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
			{
				Visit("shape.width", "m", Ribbon->WidthMeters, 0, std::nullopt, true);
				Visit("shape.fade", "ratio", Ribbon->Fade, 0, 1);
				Visit("shape.uv", "uv", Ribbon->UV);
				if (auto* Ends = std::get_if<FRibbonEnds>(&Ribbon->Source))
				{
					Visit("shape.source.start", "layerId", Ends->StartLayerId.Value);
					Visit("shape.source.end", "layerId", Ends->EndLayerId.Value);
					Visit("shape.source.jitter", "m", Ends->JitterMeters, 0);
				}
				if (auto* History = std::get_if<FRibbonHistory>(&Ribbon->Source))
				{
					Visit("shape.source.target", "layerId", History->TargetLayerId.Value);
					Visit("shape.source.limit", "limit", History->Limit);
					Visit("shape.source.amount", History->Limit == EHistoryLimit::Seconds ? "s" : "m",
					      History->Amount, 0, std::nullopt, true);
				}
				if (auto* Path = std::get_if<FRibbonPath>(&Ribbon->Source))
				{
					Visit("shape.source.points", "m", Path->Points);
					Visit("shape.source.trim.start", "ratio", Path->Trim[0], 0, 1);
					Visit("shape.source.trim.end", "ratio", Path->Trim[1], 0, 1);
				}
			}
			Visit("surface.color.r", "ratio", Layer.Surface.Color[0], 0, 1);
			Visit("surface.color.g", "ratio", Layer.Surface.Color[1], 0, 1);
			Visit("surface.color.b", "ratio", Layer.Surface.Color[2], 0, 1);
			Visit("surface.opacity", "ratio", Layer.Surface.Opacity, 0, 1);
			Visit("surface.emission", "ratio", Layer.Surface.Emission, 0);
			Visit("surface.blend", "blend", Layer.Surface.Blend);
			Visit("surface.uvSpeed.x", "1/s", Layer.Surface.UVSpeed[0]);
			Visit("surface.uvSpeed.y", "1/s", Layer.Surface.UVSpeed[1]);
			Visit("surface.uvSpin", "deg/s", Layer.Surface.UVSpin);
			if (Layer.Surface.Sheet)
			{
				Visit("surface.sheet.columns", "count", Layer.Surface.Sheet->Columns, 1, MaxCount);
				Visit("surface.sheet.rows", "count", Layer.Surface.Sheet->Rows, 1, MaxCount);
				Visit("surface.sheet.start", "count", Layer.Surface.Sheet->StartFrameIndex, 0, MaxCount);
				Visit("surface.sheet.count", "count", Layer.Surface.Sheet->FrameCount, 1, MaxCount);
				Visit("surface.sheet.fps", "fps", Layer.Surface.Sheet->FramesPerSecond, 0, std::nullopt, true);
				Visit("surface.sheet.loop", "bool", Layer.Surface.Sheet->bLoop);
			}
			Visit("surface.image", "assetId", Layer.Surface.ImageId);
			Visit("surface.mask", "assetId", Layer.Surface.MaskId);
			if (Layer.Surface.Dissolve)
			{
				Visit("surface.dissolve.noise", "assetId", Layer.Surface.Dissolve->NoiseId.Value);
				Visit("surface.dissolve.threshold", "ratio", Layer.Surface.Dissolve->Threshold, 0, 1);
				Visit("surface.dissolve.edge", "ratio", Layer.Surface.Dissolve->Edge, 0, 1);
				Visit("surface.dissolve.edgeColor.r", "ratio", Layer.Surface.Dissolve->EdgeColor[0], 0, 1);
				Visit("surface.dissolve.edgeColor.g", "ratio", Layer.Surface.Dissolve->EdgeColor[1], 0, 1);
				Visit("surface.dissolve.edgeColor.b", "ratio", Layer.Surface.Dissolve->EdgeColor[2], 0, 1);
			}
		}

		// 形式版1の列挙値を辞書と書き戻しの両方で使う。
		template <typename T> constexpr std::array<std::string_view, 2> Choices()
		{
			if constexpr (std::is_same_v<T, EEmissionSpace>)
			{
				return {"follow", "world"};
			}
			if constexpr (std::is_same_v<T, EDirection>)
			{
				return {"radial", "up"};
			}
			if constexpr (std::is_same_v<T, ERibbonUV>)
			{
				return {"stretch", "repeat"};
			}
			if constexpr (std::is_same_v<T, EHistoryLimit>)
			{
				return {"seconds", "meters"};
			}
			return {};
		}

		template <typename TOutput>
		static void Collect(const FEffectLayer& Layer, std::string_view Filter, FScope Scope, TOutput Output)
		{
			const bool bSelected = std::ranges::contains(Scope.Selection, Layer.LayerId);
			VisitProperties(
			    Layer,
			    [&](std::string_view Id, std::string_view Unit, const auto& Field,
			        std::optional<double> Min = {}, std::optional<double> Max = {}, bool bExclusive = false)
			    {
				    if (!Filter.empty() && Filter != Id)
				    {
					    return;
				    }
				    FProperty Item{std::string(Id), Unit, {}, Min, Max, bExclusive};
				    using FField = std::remove_cvref_t<decltype(Field)>;
				    if constexpr (!Choices<FField>().front().empty())
				    {
					    Item.Choices = Choices<FField>();
					    Item.Value = std::string(Item.Choices[static_cast<std::size_t>(Field)]);
				    }
				    else if constexpr (requires { Field.has_value(); })
				    {
					    Item.bOptional = true;
					    if (Field)
					    {
						    if constexpr (requires { Field->Value; })
						    {
							    Item.Value = Field->Value;
						    }
						    else
						    {
							    Item.Value = *Field;
						    }
					    }
				    }
				    else
				    {
					    Item.Value = Field;
				    }
				    Item.Type = Id == "shape.source.points" ? EValueType::Points
				                : std::holds_alternative<EBlendMode>(Item.Value) ? EValueType::Blend
				                : std::holds_alternative<EFacing>(Item.Value) ? EValueType::Facing
				                : Item.bOptional ? (Unit == "s" ? EValueType::Number : EValueType::String)
				                : std::holds_alternative<double>(Item.Value)        ? EValueType::Number
				                : std::holds_alternative<bool>(Item.Value)          ? EValueType::Boolean
				                : std::holds_alternative<std::uint32_t>(Item.Value) ? EValueType::Integer
				                                                                    : EValueType::String;
				    Item.bEditable = bSelected && !IsLocked(Scope.Locks, Layer.LayerId, Id);
				    Item.bKeyed = std::ranges::contains(Layer.Tracks, Id, &FEffectTrack::PropertyId);
				    Output(std::move(Item));
			    });
		}

		std::optional<FProperty> FindProperty(const FEffectLayer& Layer, std::string_view Id)
		{
			if (Id.empty())
			{
				return {};
			}
			std::optional<FProperty> Found;
			Collect(Layer, Id, {}, [&](FProperty Item)
			{
				Found = std::move(Item);
			});
			return Found;
		}

		void Assign(FEffectLayer& Layer, std::string_view Id, const FValue& Value)
		{
			VisitProperties(Layer,
			                [&](std::string_view Name, std::string_view, auto& Field, auto...)
			                {
				                if (Id != Name)
				                {
					                return;
				                }
				                using FField = std::remove_cvref_t<decltype(Field)>;
				                if constexpr (!Choices<FField>().front().empty())
				                {
					                Field = static_cast<FField>(std::get<std::string>(Value) == Choices<FField>()[1] ? 1 : 0);
				                }
				                else if constexpr (requires { Field.has_value(); })
				                {
					                if (std::holds_alternative<std::monostate>(Value))
					                {
						                Field.reset();
					                }
					                else if constexpr (requires { Field->Value; })
					                {
						                Field.emplace().Value = std::get<std::string>(Value);
					                }
					                else
					                {
						                Field = std::get<double>(Value);
					                }
				                }
				                else
				                {
					                Field = std::get<FField>(Value);
				                }
			                });
		}
	}

	std::vector<FProperty> Properties(const Core::FEffectLayer& Layer, FScope Scope)
	{
		std::vector<FProperty> Result;
		Private::Collect(Layer, {}, Scope, [&](FProperty Item)
		{
			Result.push_back(std::move(Item));
		});
		return Result;
	}
}
