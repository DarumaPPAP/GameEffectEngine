#pragma once
#include "Simulation.h"
#include <string_view>

namespace GEE::Simulation::Private
{
	constexpr double TicksPerSecond = 1e9;
	std::int64_t Ticks(double Seconds);
	std::uint32_t Append(std::uint32_t Hash, std::string_view Text);
	std::uint32_t AppendNumber(std::uint32_t Hash, std::int64_t Value);
	double Random(std::uint32_t Hash, std::string_view Purpose);
	FVector Transform(const std::array<FVector, 3>& Basis, const FVector& Value);
	double Interpolate(std::span<const Core::FEffectKey> Keys, double Time);
}
