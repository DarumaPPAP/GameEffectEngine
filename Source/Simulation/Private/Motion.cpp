#include "Evaluation.h"
#include <algorithm>
#include <cmath>
#include <numbers>

namespace GEE::Simulation
{
	using namespace Core;
	using namespace Private;
	namespace
	{
		constexpr double Turn = 2 * std::numbers::pi;
		FVector Circle(double Angle, double Radius)
		{
			return {std::cos(Angle) * Radius, std::sin(Angle) * Radius, 0};
		}

		// 末尾の成分番号だけが異なる FNV-1a の相関を、第2・第3成分だけ fmix32 で解く。
		double MixedComponent(std::uint32_t Hash)
		{
			Hash ^= Hash >> 16;
			Hash *= 0x85ebca6bu;
			Hash ^= Hash >> 13;
			Hash *= 0xc2b2ae35u;
			Hash ^= Hash >> 16;
			return static_cast<double>(Hash >> 8) / 16777216.;
		}

		FVector RegionPoint(const FEmissionRegion& Region, std::uint32_t Hash)
		{
			if (std::holds_alternative<FPointRegion>(Region))
			{
				return {};
			}
			const double First = Random(Hash, "region/0");
			if (const FCircleRegion* Ring = std::get_if<FCircleRegion>(&Region))
			{
				return Circle(Turn * First, Ring->RadiusMeters);
			}
			const double Second = MixedComponent(Append(Hash, "region/1"));
			if (const FPlaneRegion* Plane = std::get_if<FPlaneRegion>(&Region))
			{
				return {(First - 0.5) * Plane->ExtentMeters[0], (Second - 0.5) * Plane->ExtentMeters[1], 0};
			}
			const double Fraction = std::cbrt(MixedComponent(Append(Hash, "region/2")));
			if (const FSphereRegion* Sphere = std::get_if<FSphereRegion>(&Region))
			{
				const double Radius = Sphere->RadiusMeters * Fraction;
				const double Z = 2 * Second - 1;
				FVector Result = Circle(Turn * First, Radius * std::sqrt(1 - Z * Z));
				Result[2] = Radius * Z;
				return Result;
			}
			const FConeRegion& Cone = std::get<FConeRegion>(Region);
			const FVector Disk = Circle(Turn * First, Cone.RadiusMeters * Fraction * std::sqrt(Second));
			return {Disk[0], Cone.HeightMeters * Fraction, Disk[1]};
		}

		template <typename TEmission>
		FVector Launch(const TEmission& Emit, std::uint32_t Hash, FVector& OutVelocity)
		{
			const FVector Point = RegionPoint(Emit.Region, Hash);
			const double Speed =
			    std::lerp(Emit.SpeedMetersPerSecond[0], Emit.SpeedMetersPerSecond[1], Random(Hash, "speed/0"));
			OutVelocity = {0, Speed, 0};
			if (Emit.Direction == EDirection::Radial)
			{
				if (std::holds_alternative<FPointRegion>(Emit.Region))
				{
					OutVelocity = Circle(Turn * Random(Hash, "direction/0"), Speed);
				}
				else
				{
					const double Length = std::hypot(Point[0], Point[1], Point[2]);
					if (Length > 0)
					{
						for (std::size_t I = 0; I < 3; ++I)
						{
							OutVelocity[I] = Point[I] / Length * Speed;
						}
					}
				}
			}
			return Point;
		}

		FVector PathOffset(const std::vector<FVector>& Path, const std::vector<double>& Distances,
		                   double Progress)
		{
			const double At = Distances.back() * Progress;
			const auto Found = std::ranges::upper_bound(Distances, At);
			const std::size_t Index = static_cast<std::size_t>(Found - Distances.begin());
			FVector Result{};
			for (std::size_t I = 0; I < 3; ++I)
			{
				double Position = Path.back()[I];
				if (Index < Path.size())
				{
					const double Ratio =
					    (At - Distances[Index - 1]) / (Distances[Index] - Distances[Index - 1]);
					Position = std::lerp(Path[Index - 1][I], Path[Index][I], Ratio);
				}
				Result[I] = Position - Path.front()[I];
			}
			return Result;
		}

		bool IsFinite(const FVector& Value)
		{
			return std::isfinite(Value[0]) && std::isfinite(Value[1]) && std::isfinite(Value[2]);
		}
	}

	bool FSimulation::Sample(const FSource& Source, const FPlacement& Frame, std::int64_t Time,
	                         std::uint32_t Hash, FElement& OutElement) const
	{
		const FLayer& Layer = Shared[OutElement.Birth.LayerIndex];
		const FEffectMotion& Motion = Source.Motion;
		FVector Point{};
		FVector& Velocity = OutElement.Birth.Velocity;
		if (const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Source.Emission))
		{
			Point = Launch(*Burst, Hash, Velocity);
		}
		if (const FRateEmission* Rate = std::get_if<FRateEmission>(&Source.Emission))
		{
			Point = Launch(*Rate, Hash, Velocity);
		}
		FVector Offset = Motion.OffsetMeters.value_or(FVector{});
		OutElement.RotationDegrees = Motion.RotationDegrees.value_or(FVector{});
		OutElement.Scale = Motion.Scale.value_or(FVector{1, 1, 1});
		OutElement.Color = Layer.Surface.Color;
		OutElement.Opacity = Layer.Surface.Opacity;
		OutElement.Emission = Layer.Surface.Emission;
		if (Layer.Surface.Dissolve)
		{
			OutElement.DissolveThreshold = Layer.Surface.Dissolve->Threshold;
		}
		if (const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape))
		{
			OutElement.RadiusMeters = Arc->RadiusMeters;
			OutElement.WidthMeters = Arc->WidthMeters;
			OutElement.AngleDegrees = Arc->AngleDegrees;
			OutElement.Trim = Arc->Trim;
		}
		if (const FLineShape* Line = std::get_if<FLineShape>(&Layer.Shape))
		{
			OutElement.WidthMeters = Line->WidthMeters;
			OutElement.Trim = Line->Trim;
		}
		if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Layer.Shape))
		{
			OutElement.WidthMeters = Ribbon->WidthMeters;
			if (const FRibbonPath* Path = std::get_if<FRibbonPath>(&Ribbon->Source))
			{
				OutElement.Trim = Path->Trim;
			}
		}
		double Progress = Motion.Progress.value_or(0);
		for (const FCurve& Curve : Source.Curves)
		{
			if (Curve.Target <= ETarget::Scale)
			{
				continue;
			}
			const double Value =
			    Interpolate(Curve.Keys, Curve.Axis == ETimeAxis::Seconds ? static_cast<double>(Time)
			                                                             : OutElement.LifeRatio);
			switch (Curve.Target)
			{
			case ETarget::Offset:
				Offset[Curve.Component] = Value;
				break;
			case ETarget::ParticleRotation:
				OutElement.RotationDegrees[Curve.Component] = Value;
				break;
			case ETarget::ParticleScale:
				OutElement.Scale[Curve.Component] = Value;
				break;
			case ETarget::Color:
				OutElement.Color[Curve.Component] = Value;
				break;
			case ETarget::Opacity:
				OutElement.Opacity = Value;
				break;
			case ETarget::Emission:
				OutElement.Emission = Value;
				break;
			case ETarget::Radius:
				OutElement.RadiusMeters = Value;
				break;
			case ETarget::Width:
				OutElement.WidthMeters = Value;
				break;
			case ETarget::Angle:
				OutElement.AngleDegrees = Value;
				break;
			case ETarget::TrimStart:
				OutElement.Trim[0] = Value;
				break;
			case ETarget::TrimEnd:
				OutElement.Trim[1] = Value;
				break;
			case ETarget::Threshold:
				OutElement.DissolveThreshold = Value;
				break;
			case ETarget::Progress:
				Progress = Value;
				break;
			default:
				return false;
			}
		}
		const double Age = OutElement.AgeSeconds;
		const double Drag = Motion.Drag;
		const double Product = Drag * Age;
		double SpeedFactor = Age;
		double GravityFactor = Age * Age / 2;
		if (Product > 0)
		{
			SpeedFactor =
			    Product < 1e-4 ? Age * (1 - Product / 2 + Product * Product / 6) : -std::expm1(-Product) / Drag;
			// a と q がほぼ等しい場合の桁落ちを避ける。
			GravityFactor = Product < 1e-4 ? Age * Age * (0.5 - Product / 6 + Product * Product / 24)
			                               : (Age - SpeedFactor) / Drag;
		}
		const FPlaneShape* Plane = std::get_if<FPlaneShape>(&Layer.Shape);
		if (Plane && Plane->Facing == EFacing::Velocity)
		{
			// 一定加速度と抵抗による変位を微分する。誕生時の初速は変更しない。
			const double Decay = Product > 0 ? std::exp(-Product) : 1;
			FVector Local{};
			for (std::size_t Axis = 0; Axis < 3; ++Axis)
			{
				Local[Axis] = Velocity[Axis] * Decay + Motion.Acceleration[Axis] * SpeedFactor;
			}
			OutElement.TravelDirection = Transform(Frame.Basis, Local);
		}
		if (Motion.AmplitudeMeters > 0)
		{
			const double Phase = Turn * Random(Hash, "phase/0");
			Point[0] +=
			    Motion.AmplitudeMeters * (std::sin(Turn * Motion.FrequencyHz * Age + Phase) - std::sin(Phase));
		}
		const FVector Path = Motion.Path ? PathOffset(*Motion.Path, Source.Distances, Progress) : FVector{};
		for (std::size_t I = 0; I < 3; ++I)
		{
			Point[I] +=
			    Velocity[I] * SpeedFactor + Motion.Acceleration[I] * GravityFactor + Offset[I] + Path[I];
			OutElement.RotationDegrees[I] += Motion.SpinDegreesPerSecond[I] * Age;
		}
		OutElement.Basis = Frame.Basis;
		OutElement.Position = Transform(Frame.Basis, Point);
		for (std::size_t I = 0; I < 3; ++I)
		{
			OutElement.Position[I] += Frame.Origin[I];
		}
		return IsFinite(OutElement.Position) && IsFinite(OutElement.RotationDegrees) &&
		       std::ranges::all_of(Frame.Basis, IsFinite);
	}
}
