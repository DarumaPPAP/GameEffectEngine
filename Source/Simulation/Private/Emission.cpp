#include "Evaluation.h"
#include <algorithm>
#include <cmath>
#include <new>
#include <numeric>
#include <utility>

namespace GEE::Simulation
{
	using namespace Core;
	using namespace Private;
	namespace
	{
		// n/r を直接丸める。極小の毎秒数でも最初の点は常に周期の先頭。
		std::int64_t Offset(std::int64_t Ordinal, double Rate)
		{
			return Ticks(static_cast<double>(Ordinal) / Rate);
		}

		// 発生間隔が1ns以上なので、区間長を通番の上界にできる。
		std::int64_t LowerBound(std::int64_t Time, double Rate)
		{
			std::int64_t Low = 0;
			std::int64_t High = Time;
			while (Low < High)
			{
				const std::int64_t Mid = std::midpoint(Low, High);
				const std::int64_t Value = Offset(Mid, Rate);
				if (Value >= 0 && Value < Time)
				{
					Low = Mid + 1;
				}
				else
				{
					High = Mid;
				}
			}
			return Low;
		}
	}

	std::expected<FFrame, FValidationError> FSimulation::Evaluate(double TimeSeconds, std::size_t MaxCandidates,
	                                                              FFrame Storage) const
	{
		const std::int64_t Time = Ticks(TimeSeconds);
		if (Time < 0 || Time >= Duration)
		{
			return std::unexpected(FValidationError{"/time", "作品時刻が範囲外です"});
		}
		Storage.clear();
		std::size_t Remaining = std::min(MaxCandidates, Storage.max_size());
		for (std::size_t Index = 0; Index < Sources.size(); ++Index)
		{
			const FSource& Source = Sources[Index];
			if (!Source.bVisible || Time < Source.Start)
			{
				continue;
			}
			const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Source.Emission);
			const FRateEmission* Rate = std::get_if<FRateEmission>(&Source.Emission);
			const bool bSingle = !Rate && !Burst;
			if ((Rate && Rate->ParticlesPerSecond == 0) || (Burst && Burst->BurstCount == 0) ||
			    (bSingle && Time >= Source.End))
			{
				continue;
			}
			const bool bWorld =
			    Burst ? Burst->Space == EEmissionSpace::World : Rate && Rate->Space == EEmissionSpace::World;
			const auto Reject = [&](const char* Reason)
			{
				return std::unexpected(FValidationError{Shared[Index].Id.Value, Reason});
			};
			// 消滅時刻の加算を避け、最大寿命に届き得る周期だけを列挙する。
			const std::int64_t FirstTime = std::max(Source.Start, Time - Source.MaxLife + 1);
			const std::int64_t LastTime = std::min(Time, Source.End - 1);
			if (LastTime < FirstTime)
			{
				continue;
			}
			const std::int64_t LastCycle = (LastTime - Source.Start) / Source.Period;
			const std::int64_t FirstCycle = bSingle ? LastCycle : (FirstTime - Source.Start) / Source.Period;
			// World の連続発生でも、発生元から根まで変形キーがなければ全粒で同じ配置を使える。
			const FPlaneShape* Plane = std::get_if<FPlaneShape>(&Shared[Index].Shape);
			const bool bVelocity = Plane && Plane->Facing == EFacing::Velocity;
			bool bAnimatedPlacement = false;
			if ((bWorld && Rate) || (!bWorld && bVelocity))
			{
				for (const FSource* Node = &Source; Node; Node = Node->Parent ? &Sources[*Node->Parent] : nullptr)
				{
					// Compile で変形曲線を先頭に並べている。
					if (!Node->Curves.empty() && Node->Curves.front().Target <= ETarget::Scale)
					{
						bAnimatedPlacement = true;
						break;
					}
				}
			}
			const bool bPerBirth = bWorld && Rate && bAnimatedPlacement;
			const bool bSampleDirection = bVelocity && ((!bWorld && bAnimatedPlacement) ||
			    Source.Motion.AmplitudeMeters > 0 || std::ranges::any_of(Source.Curves, [](const FCurve& Curve)
			    {
				    return Curve.Target == ETarget::Offset || Curve.Target == ETarget::Progress;
			    }));
			FPlacement Frame{};
			if (!bWorld || (Rate && !bPerBirth))
			{
				Frame = Placement(Index, Time);
			}
			for (std::int64_t Cycle = FirstCycle; Cycle <= LastCycle; ++Cycle)
			{
				const std::int64_t Begin = Source.Start + Cycle * Source.Period;
				const std::int64_t Length = std::min(Source.Period, Source.End - Begin);
				if (Burst && Begin < FirstTime)
				{
					continue;
				}
				const std::int64_t First =
				    Rate ? LowerBound(std::max<std::int64_t>(0, FirstTime - Begin), Rate->ParticlesPerSecond)
				         : 0;
				const std::int64_t End =
				    Rate    ? LowerBound(std::min(Length, LastTime - Begin + 1), Rate->ParticlesPerSecond)
				    : Burst ? Burst->BurstCount
				            : 1;
				if (End <= First)
				{
					continue;
				}
				const std::size_t Count = static_cast<std::size_t>(End - First);
				if (Count > Remaining)
				{
					return Reject("発生候補が指定された容量を超えました");
				}
				Remaining -= Count;
				const std::size_t Needed = Storage.size() + Count;
				if (Needed > Storage.capacity())
				{
					try
					{
						Storage.reserve(std::max(
						    Needed, std::min({Storage.max_size(), MaxCandidates, Storage.capacity() * 2})));
					}
					catch (const std::bad_alloc&)
					{
						return Reject("生存配列のメモリが不足しています");
					}
				}
				const std::uint32_t CycleHash = AppendNumber(Source.Hash, Cycle);
				if (bWorld && Burst)
				{
					Frame = Placement(Index, Begin);
				}
				for (std::int64_t Ordinal = First; Ordinal < End; ++Ordinal)
				{
					const std::int64_t Delay = Rate ? Offset(Ordinal, Rate->ParticlesPerSecond) : 0;
					if (Delay < 0 || Delay >= Length || Delay > Time - Begin ||
					    (Rate && Ordinal > 0 && Delay <= Offset(Ordinal - 1, Rate->ParticlesPerSecond)))
					{
						return Reject("発生時刻が表現範囲外です");
					}
					const std::int64_t Birth = Begin + Delay;
					const std::int64_t Age = Time - Birth;
					const std::uint32_t Hash = AppendNumber(CycleHash, Ordinal);
					std::int64_t Life = Length;
					if (!bSingle)
					{
						const std::array<double, 2>& Range = Burst ? Burst->LifeSeconds : Rate->LifeSeconds;
						Life = Range[0] == Range[1] ? Source.MaxLife
						                            : Ticks(std::lerp(Range[0], Range[1], Random(Hash, "life/0")));
					}
					if (Age >= Life)
					{
						continue;
					}
					if (bPerBirth)
					{
						Frame = Placement(Index, Birth);
					}
					FElement& Element = Storage.emplace_back();
					Element.Birth = {Index, Cycle, Ordinal, Birth, Life, {}};
					Element.AgeSeconds = static_cast<double>(Age) / TicksPerSecond;
					Element.LifeRatio = static_cast<double>(Age) / static_cast<double>(Life);
					if (!Sample(Source, Frame, Time, Hash, Element))
					{
						return Reject("評価値が有限ではありません");
					}
					if (bSampleDirection && Life > 1 && Duration - Birth > 1)
					{
						// 曲線・親の動きも含め、同じ粒の隣接時刻から向きを求める。終端では後方差分を使う。
						const bool bForward = Age < Life - 1 && Time < Duration - 1;
						const std::int64_t OtherTime = Time + (bForward ? 1 : -1);
						const std::int64_t OtherAge = OtherTime - Birth;
						FElement Other{};
						Other.Birth = Element.Birth;
						Other.AgeSeconds = static_cast<double>(OtherAge) / TicksPerSecond;
						Other.LifeRatio = static_cast<double>(OtherAge) / static_cast<double>(Life);
						const FPlacement OtherFrame = bWorld ? Frame : Placement(Index, OtherTime);
						if (!Sample(Source, OtherFrame, OtherTime, Hash, Other))
						{
							return Reject("進行方向の評価値が有限ではありません");
						}
						for (std::size_t Axis = 0; Axis < 3; ++Axis)
						{
							const double Change = Other.Position[Axis] - Element.Position[Axis];
							Element.TravelDirection[Axis] = bForward ? Change : -Change;
						}
					}
					if (bVelocity && !std::ranges::all_of(Element.TravelDirection, [](double Value)
					    {
						    return std::isfinite(Value);
					    }))
					{
						return Reject("進行方向が表現範囲外です");
					}
					if (const FRibbonShape* Ribbon = std::get_if<FRibbonShape>(&Shared[Index].Shape))
					{
						try
						{
							if (!BuildRibbon(*Ribbon, Time, Hash, Element, Remaining))
							{
								return Reject("帯の標本数または座標が範囲外です");
							}
						}
						catch (const std::bad_alloc&)
						{
							return Reject("帯の点列のメモリが不足しています");
						}
					}
				}
			}
		}
		return Storage;
	}
}
