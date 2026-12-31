#include "Simulation.h"
#include "Evaluation.h"
#include <algorithm>
#include <cmath>
#include <numbers>
#include <new>
#include <string_view>
#include <unordered_map>
#include <utility>

namespace GEE::Simulation
{
	using namespace Core;
	using namespace Private;
	namespace Private
	{

		double Distance(const FVector& A, const FVector& B)
		{
			return std::hypot(A[0] - B[0], A[1] - B[1], A[2] - B[2]);
		}

		std::array<FVector, 3> Basis(const FVector& Degrees, const FVector& Scale)
		{
			const double Factor = std::numbers::pi / 180;
			const double X = Degrees[0] * Factor;
			const double Y = Degrees[1] * Factor;
			const double Z = Degrees[2] * Factor;
			const double Cx = std::cos(X);
			const double Sx = std::sin(X);
			const double Cy = std::cos(Y);
			const double Sy = std::sin(Y);
			const double Cz = std::cos(Z);
			const double Sz = std::sin(Z);
			return {FVector{Cz * Cy * Scale[0], Sz * Cy * Scale[0], -Sy * Scale[0]},
			        FVector{(Cz * Sy * Sx - Sz * Cx) * Scale[1], (Sz * Sy * Sx + Cz * Cx) * Scale[1],
			                Cy * Sx * Scale[1]},
			        FVector{(Cz * Sy * Cx + Sz * Sx) * Scale[2], (Sz * Sy * Cx - Cz * Sx) * Scale[2],
			                Cy * Cx * Scale[2]}};
		}
	}

	std::span<const FLayer> FSimulation::Layers() const
	{
		return Shared;
	}

	std::expected<FSimulation, FValidationError> FSimulation::Compile(const FEffectDocument& Document)
	try
	{
		const std::expected<void, FValidationError> Valid = ValidateDocument(Document, ETimePrecision::Evaluation);
		if (!Valid)
		{
			return std::unexpected(Valid.error());
		}
		FSimulation Result;
		Result.Duration = Ticks(Document.DurationSeconds);
		std::unordered_map<std::string_view, std::size_t> Indices;
		for (std::size_t Index = 0; Index < Document.Layers.size(); ++Index)
		{
			Indices.emplace(Document.Layers[Index].LayerId.Value, Index);
		}
		Result.Shared.reserve(Document.Layers.size());
		Result.Sources.reserve(Document.Layers.size());
		const std::uint32_t Seed = AppendNumber(2166136261u, Document.Seed);
		for (const FEffectLayer& Layer : Document.Layers)
		{
			const auto Reject = [&](const char* Reason)
			{
				return std::unexpected(FValidationError{Layer.LayerId.Value, Reason});
			};
			Result.Shared.push_back({Layer.LayerId, Layer.Shape, Layer.Surface});
			FSource& Source = Result.Sources.emplace_back();
			if (Layer.ParentLayerId)
			{
				Source.Parent = Indices.at(Layer.ParentLayerId->Value);
			}
			if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
			{
				if (const FRibbonEnds* Ends = std::get_if<FRibbonEnds>(&Ribbon->Source))
				{
					Source.Anchors = {Indices.at(Ends->StartLayerId.Value), Indices.at(Ends->EndLayerId.Value)};
				}
				if (const FRibbonHistory* History = std::get_if<FRibbonHistory>(&Ribbon->Source))
				{
					Source.Anchors[0] = Indices.at(History->TargetLayerId.Value);
					if (History->Limit == EHistoryLimit::Seconds && Ticks(History->Amount) <= 0)
					{
						return Reject("履歴の秒数が表現範囲外です");
					}
				}
			}
			Source.Start = Ticks(Layer.StartTimeSeconds);
			Source.End = Ticks(Layer.EndTimeSeconds);
			Source.Period = Layer.PeriodSeconds ? Ticks(*Layer.PeriodSeconds) : Source.End - Source.Start;
			Source.Hash = Append(Append(Seed, Layer.LayerId.Value), "/");
			Source.bVisible = Layer.bIsVisible;
			Source.Emission = Layer.Emission;
			Source.MaxLife = Source.Period;
			if (const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Layer.Emission))
			{
				Source.MaxLife = Ticks(Burst->LifeSeconds[1]);
			}
			if (const FRateEmission* Rate = std::get_if<FRateEmission>(&Layer.Emission))
			{
				Source.MaxLife = Ticks(Rate->LifeSeconds[1]);
			}
			Source.Transform = Layer.Transform;
			Source.Motion = Layer.Motion;
			if (Source.Motion.Path)
			{
				const std::vector<FVector>& Path = *Source.Motion.Path;
				Source.Distances.reserve(Path.size());
				Source.Distances.push_back(0);
				for (std::size_t I = 1; I < Path.size(); ++I)
				{
					Source.Distances.push_back(Source.Distances.back() + Distance(Path[I], Path[I - 1]));
				}
				if (!std::isfinite(Source.Distances.back()))
				{
					return Reject("経路長が表現範囲外です");
				}
			}
			for (const FEffectTrack& Track : Layer.Tracks)
			{
				struct FBinding
				{
					std::string_view Id;
					ETarget Target;
					std::size_t Component;
				};
				static constexpr std::array<FBinding, 32> Bindings{
				    {{"transform.position.x", ETarget::Position, 0},
				     {"transform.position.y", ETarget::Position, 1},
				     {"transform.position.z", ETarget::Position, 2},
				     {"transform.rotation.x", ETarget::Rotation, 0},
				     {"transform.rotation.y", ETarget::Rotation, 1},
				     {"transform.rotation.z", ETarget::Rotation, 2},
				     {"transform.scale.x", ETarget::Scale, 0},
				     {"transform.scale.y", ETarget::Scale, 1},
				     {"transform.scale.z", ETarget::Scale, 2},
				     {"motion.offset.x", ETarget::Offset, 0},
				     {"motion.offset.y", ETarget::Offset, 1},
				     {"motion.offset.z", ETarget::Offset, 2},
				     {"motion.rotation.x", ETarget::ParticleRotation, 0},
				     {"motion.rotation.y", ETarget::ParticleRotation, 1},
				     {"motion.rotation.z", ETarget::ParticleRotation, 2},
				     {"motion.scale.x", ETarget::ParticleScale, 0},
				     {"motion.scale.y", ETarget::ParticleScale, 1},
				     {"motion.scale.z", ETarget::ParticleScale, 2},
				     {"surface.color.r", ETarget::Color, 0},
				     {"surface.color.g", ETarget::Color, 1},
				     {"surface.color.b", ETarget::Color, 2},
				     {"surface.opacity", ETarget::Opacity, 0},
				     {"surface.emission", ETarget::Emission, 0},
				     {"shape.radius", ETarget::Radius, 0},
				     {"shape.width", ETarget::Width, 0},
				     {"shape.angle", ETarget::Angle, 0},
				     {"shape.trim.start", ETarget::TrimStart, 0},
				     {"shape.trim.end", ETarget::TrimEnd, 0},
				     {"shape.source.trim.start", ETarget::TrimStart, 0},
				     {"shape.source.trim.end", ETarget::TrimEnd, 0},
				     {"surface.dissolve.threshold", ETarget::Threshold, 0},
				     {"motion.progress", ETarget::Progress, 0}}};
				const auto Found = std::ranges::find(Bindings, Track.PropertyId, &FBinding::Id);
				if (Found == Bindings.end() ||
				    (Track.TimeAxis != ETimeAxis::Seconds && Track.TimeAxis != ETimeAxis::LifeRatio))
				{
					return Reject("未対応の評価項目です");
				}
				FCurve& Curve = Source.Curves.emplace_back();
				Curve.Target = Found->Target;
				Curve.Component = Found->Component;
				Curve.Axis = Track.TimeAxis;
				Curve.Keys.reserve(Track.Keys.size());
				for (const FEffectKey& Key : Track.Keys)
				{
					Curve.Keys.push_back({{}, Key.Time, Key.Value, Key.Interpolation, Key.Handles});
				}
				std::ranges::sort(Curve.Keys, {}, &FEffectKey::Time);
				for (FEffectKey& Key : Curve.Keys)
				{
					const std::int64_t Tick = Ticks(Key.Time);
					if (Key.Interpolation > EInterpolationMode::Bezier ||
					    Key.Interpolation < EInterpolationMode::Hold)
					{
						return Reject("未対応の補間です");
					}
					if (Curve.Axis == ETimeAxis::Seconds)
					{
						Key.Time = static_cast<double>(Tick);
					}
				}
			}
			std::ranges::sort(Source.Curves, {}, &FCurve::Target);
		}
		// 前方参照も含めて変換した後で、対象と親の折り返し時刻をまとめる。
		for (std::size_t Index = 0; Index < Result.Shared.size(); ++Index)
		{
			const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Result.Shared[Index].Shape);
			if (!Ribbon || !std::holds_alternative<FRibbonHistory>(Ribbon->Source))
			{
				continue;
			}
			FSource& Source = Result.Sources[Index];
			auto& Times = Source.HistoryKeys;
			for (std::optional<std::size_t> Id = Source.Anchors[0]; Id; Id = Result.Sources[*Id].Parent)
			{
				for (const FCurve& Curve : Result.Sources[*Id].Curves)
				{
					if (Curve.Target > ETarget::Scale)
					{
						break;
					}
					for (const FEffectKey& Key : Curve.Keys)
					{
						Times.push_back(static_cast<std::int64_t>(Key.Time));
					}
				}
			}
			std::ranges::sort(Times);
			Times.erase(std::unique(Times.begin(), Times.end()), Times.end());
		}
		return Result;
	}
	catch (const std::bad_alloc&)
	{
		return std::unexpected(FValidationError{"/", "評価用データのメモリ不足です"});
	}

	// 保存順と依存順を切り離す。子の基底・原点に各親を順に左から掛け、再帰を避ける。
	FSimulation::FPlacement FSimulation::Placement(std::size_t Index, std::int64_t Time) const
	{
		FPlacement Result{};
		bool bFirst = true;
		while (true)
		{
			const FSource& Source = Sources[Index];
			FEffectTransform Local = Source.Transform;
			for (const FCurve& Curve : Source.Curves)
			{
				if (Curve.Target > ETarget::Scale)
				{
					break;
				}
				FVector& Value = Curve.Target == ETarget::Position   ? Local.PositionMeters
				                 : Curve.Target == ETarget::Rotation ? Local.RotationDegrees
				                                                     : Local.Scale;
				Value[Curve.Component] = Interpolate(Curve.Keys, static_cast<double>(Time));
			}
			const std::array<FVector, 3> Matrix = Basis(Local.RotationDegrees, Local.Scale);
			if (bFirst)
			{
				Result = {Local.PositionMeters, Matrix};
				bFirst = false;
			}
			else
			{
				Result.Origin = Transform(Matrix, Result.Origin);
				for (std::size_t I = 0; I < 3; ++I)
				{
					Result.Origin[I] += Local.PositionMeters[I];
					Result.Basis[I] = Transform(Matrix, Result.Basis[I]);
				}
			}
			if (!Source.Parent)
			{
				return Result;
			}
			Index = *Source.Parent;
		}
	}
}
