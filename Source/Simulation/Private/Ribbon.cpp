#include "Simulation.h"
#include "Evaluation.h"
#include <algorithm>
#include <cmath>

namespace GEE::Simulation
{
	using namespace Core;
	using namespace Private;
	namespace
	{
		FVector Between(const FVector& A, const FVector& B, double Ratio)
		{
			return {std::lerp(A[0], B[0], Ratio), std::lerp(A[1], B[1], Ratio), std::lerp(A[2], B[2], Ratio)};
		}

		// 作品0秒を基準に、丸めた1/120秒の格子のうち直前の点を求める。
		std::int64_t PreviousSample(std::int64_t Time)
		{
			constexpr std::int64_t Second = static_cast<std::int64_t>(TicksPerSecond);
			constexpr std::int64_t Frequency = 120;
			const std::int64_t Base = (Time - 1) / Second * Second;
			const std::int64_t Index = ((Time - Base) * Frequency - Frequency / 2 - 1) / Second;
			return Base + (Index * Second + Frequency / 2) / Frequency;
		}
	}

	bool FSimulation::BuildRibbon(const FRibbonShape& Ribbon, std::int64_t Time, std::uint32_t Hash,
	                              FElement& OutElement, std::size_t& Remaining) const
	{
		const FSource& Source = Sources[OutElement.Birth.LayerIndex];
		std::vector<FVector>& Points = OutElement.RibbonPoints;
		if (const FRibbonPath* Path = std::get_if<FRibbonPath>(&Ribbon.Source))
		{
			const std::vector<FVector>& Input = Path->Points;
			if (Input.size() > Remaining)
			{
				return false;
			}
			Remaining -= Input.size();
			double Total = 0;
			std::size_t SegmentCount = 0;
			for (std::size_t I = 1; I < Input.size(); ++I)
			{
				const double Length = Distance(Input[I - 1], Input[I]);
				Total += Length;
				if (Length > 0)
				{
					++SegmentCount;
				}
			}
			if (!std::isfinite(Total))
			{
				return false;
			}
			// 部分表示では短い区間のために経路全体の領域を確保しない。
			if (SegmentCount && OutElement.Trim[0] == 0 && OutElement.Trim[1] == 1)
			{
				Points.reserve(SegmentCount + 1);
			}
			const std::array<FVector, 3> Local = Basis(OutElement.RotationDegrees, OutElement.Scale);
			const auto Append = [&](const FVector& Point)
			{
				FVector World = Transform(OutElement.Basis, Transform(Local, Point));
				for (std::size_t I = 0; I < 3; ++I)
				{
					World[I] += OutElement.Position[I];
				}
				Points.push_back(World);
			};
			double Offset = 0;
			for (std::size_t I = 1; I < Input.size(); ++I)
			{
				const double Length = Distance(Input[I - 1], Input[I]);
				const double Start = std::max(0., OutElement.Trim[0] * Total - Offset);
				const double End = std::min(Length, OutElement.Trim[1] * Total - Offset);
				if (Start < End)
				{
					if (Points.empty())
					{
						Append(Between(Input[I - 1], Input[I], Start / Length));
					}
					Append(Between(Input[I - 1], Input[I], End / Length));
				}
				Offset += Length;
			}
		}
		else if (const FRibbonEnds* Ends = std::get_if<FRibbonEnds>(&Ribbon.Source))
		{
			const int Segments = Ends->JitterMeters > 0 ? 16 : 1;
			if (Remaining <= static_cast<std::size_t>(Segments))
			{
				return false;
			}
			Remaining -= static_cast<std::size_t>(Segments + 1);
			const FVector A = Placement(Source.Anchors[0], Time).Origin;
			const FVector B = Placement(Source.Anchors[1], Time).Origin;
			const double Length = Distance(A, B);
			if (Length == 0)
			{
				return true;
			}
			Points.reserve(static_cast<std::size_t>(Segments + 1));
			// 最も長い投影面で軸に垂直な方向を選び、同じ時刻では同じ揺れにする。
			FVector Side{A[1] - B[1], B[0] - A[0], 0};
			if (std::abs(B[2] - A[2]) > std::abs(Side[1]))
			{
				Side = {0, B[2] - A[2], A[1] - B[1]};
			}
			const double Magnitude = Distance({}, Side);
			const std::uint32_t Phase = AppendNumber(Hash, Time / 50000000);
			Points.push_back(A);
			for (int I = 1; I < Segments; ++I)
			{
				const double R = static_cast<double>(I) / Segments;
				const double Wave = (2 * Random(AppendNumber(Phase, I), "jitter/0") - 1) * (4 * R * (1 - R));
				FVector Point = Between(A, B, R);
				for (std::size_t Axis = 0; Axis < 3; ++Axis)
				{
					Point[Axis] += Side[Axis] / Magnitude * Wave * Ends->JitterMeters;
				}
				Points.push_back(Point);
			}
			Points.push_back(B);
		}
		else
		{
			const FRibbonHistory& History = std::get<FRibbonHistory>(Ribbon.Source);
			const bool bDistance = History.Limit == EHistoryLimit::Meters;
			const std::int64_t Begin = bDistance ? Source.Start : std::max(Source.Start, Time - Ticks(History.Amount));
			auto Key = std::ranges::lower_bound(Source.HistoryKeys, Time);
			double Left = History.Amount;
			// 新しい方から遡り、距離に達した段階で標本の取得を止める。
			for (std::int64_t Tick = Time;;)
			{
				if (!Remaining)
				{
					return false;
				}
				--Remaining;
				const FVector Point = Placement(Source.Anchors[0], Tick).Origin;
				if (bDistance && !Points.empty())
				{
					const double Length = Distance(Points.back(), Point);
					if (!std::isfinite(Length))
					{
						return false;
					}
					if (Length >= Left)
					{
						Points.push_back(Between(Points.back(), Point, Left / Length));
						break;
					}
					Left -= Length;
				}
				Points.push_back(Point);
				if (Tick == Begin)
				{
					break;
				}
				Tick = std::max(Begin, PreviousSample(Tick));
				if (Key != Source.HistoryKeys.begin() && *(Key - 1) >= Tick)
				{
					Tick = *--Key;
				}
			}
			std::ranges::reverse(Points);
		}
		for (const FVector& Point : Points)
		{
			if (!std::isfinite(Point[0]) || !std::isfinite(Point[1]) || !std::isfinite(Point[2]))
			{
				return false;
			}
		}
		return true;
	}
}
