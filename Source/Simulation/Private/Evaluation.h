#pragma once
#include "Simulation.h"
#include <string_view>

namespace GEE::Simulation::Private
{
	std::uint32_t Append(std::uint32_t Hash, std::string_view Text);
	std::uint32_t AppendNumber(std::uint32_t Hash, std::int64_t Value);
	double Random(std::uint32_t Hash, std::string_view Purpose);
	double Distance(const FVector& A, const FVector& B);
	std::array<FVector, 3> Basis(const FVector& Degrees, const FVector& Scale);
	FVector Transform(const std::array<FVector, 3>& Basis, const FVector& Value);
}
