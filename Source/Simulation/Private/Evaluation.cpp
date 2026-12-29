#include "Evaluation.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iterator>

namespace GEE::Simulation::Private
{
	std::int64_t Ticks(double Seconds)
	{
		const double Rounded = std::round(Seconds * TicksPerSecond);
		if (!(Seconds >= 0 && Rounded < 0x1p63))
		{
			return -1;
		}
		return static_cast<std::int64_t>(Rounded);
	}

	std::uint32_t Append(std::uint32_t Hash, std::string_view Text)
	{
		for (const char Byte : Text)
		{
			Hash = (Hash ^ static_cast<unsigned char>(Byte)) * 16777619u;
		}
		return Hash;
	}

	// 数値と区切りをその場で畳み込み、粒ごとの文字列確保を避ける。
	std::uint32_t AppendNumber(std::uint32_t Hash, std::int64_t Value)
	{
		char Buffer[24];
		const std::to_chars_result Result = std::to_chars(std::begin(Buffer), std::end(Buffer), Value);
		*Result.ptr = '/';
		return Append(Hash, std::string_view(Buffer, Result.ptr + 1));
	}

	double Random(std::uint32_t Hash, std::string_view Purpose)
	{
		return static_cast<double>(Append(Hash, Purpose) >> 8) / 16777216.;
	}

	FVector Transform(const std::array<FVector, 3>& Basis, const FVector& Value)
	{
		FVector Result;
		for (std::size_t I = 0; I < 3; ++I)
		{
			Result[I] = Basis[0][I] * Value[0] + Basis[1][I] * Value[1] + Basis[2][I] * Value[2];
		}
		return Result;
	}

	static double Cubic(double A, double B, double C, double D, double T)
	{
		const double Middle = std::lerp(B, C, T);
		return std::lerp(std::lerp(std::lerp(A, B, T), Middle, T), std::lerp(Middle, std::lerp(C, D, T), T), T);
	}

	double Interpolate(std::span<const Core::FEffectKey> Keys, double Time)
	{
		if (Time <= Keys.front().Time)
		{
			return Keys.front().Value;
		}
		if (Time >= Keys.back().Time)
		{
			return Keys.back().Value;
		}
		const auto Right = std::ranges::upper_bound(Keys, Time, {}, &Core::FEffectKey::Time);
		const Core::FEffectKey& Left = *(Right - 1);
		if (Left.Interpolation == Core::EInterpolationMode::Hold || Left.Time == Time)
		{
			return Left.Value;
		}
		const double Ratio = (Time - Left.Time) / (Right->Time - Left.Time);
		if (Left.Interpolation == Core::EInterpolationMode::Linear)
		{
			return std::lerp(Left.Value, Right->Value, Ratio);
		}
		const std::array<double, 2>& A = Left.Handles->front();
		const std::array<double, 2>& B = Left.Handles->back();
		double Low = 0;
		double High = 1;
		for (int I = 0; I < 54; ++I)
		{
			const double Test = (Low + High) * 0.5;
			if (Cubic(0, A[0], B[0], 1, Test) < Ratio)
			{
				Low = Test;
			}
			else
			{
				High = Test;
			}
		}
		return Cubic(Left.Value, A[1], B[1], Right->Value, (Low + High) * 0.5);
	}
}
