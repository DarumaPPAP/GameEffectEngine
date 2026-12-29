#include "Simulation.h"
#include "EditSession.h"
#define NOMINMAX
#include <Windows.h>
#include <Psapi.h>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <new>
#include <optional>
#include <stdexcept>
#include <utility>

namespace
{
	struct FMeasurement
	{
		std::size_t Allocations{};
		std::size_t Bytes{};
		double Microseconds{};
	};
	FMeasurement Current;
	bool bCounting = false;
}

// 計測専用実行ファイルだけで、単一スレッドの通常の C++ 確保を数える。
void* operator new(std::size_t Size)
{
	void* Memory = std::malloc(Size ? Size : 1);
	if (!Memory)
	{
		throw std::bad_alloc();
	}
	if (bCounting)
	{
		++Current.Allocations;
		Current.Bytes += Size;
	}
	return Memory;
}
void operator delete(void* Memory) noexcept
{
	std::free(Memory);
}
void operator delete(void* Memory, std::size_t) noexcept
{
	std::free(Memory);
}
void* operator new[](std::size_t Size)
{
	return ::operator new(Size);
}
void operator delete[](void* Memory) noexcept
{
	::operator delete(Memory);
}
void operator delete[](void* Memory, std::size_t) noexcept
{
	::operator delete(Memory);
}

namespace GEE::Tests
{
	using namespace Core;
	using namespace Simulation;
	using namespace Application;
	using namespace Editing;
	using namespace Persistence;
	template <typename TAction> FMeasurement Measure(TAction Action)
	{
		Current = {};
		bCounting = true;
		const std::chrono::steady_clock::time_point Start = std::chrono::steady_clock::now();
		Action();
		const std::chrono::steady_clock::time_point End = std::chrono::steady_clock::now();
		bCounting = false;
		Current.Microseconds = std::chrono::duration<double, std::micro>(End - Start).count();
		return Current;
	}

	void Benchmark(FEffectDocument Hit)
	{
		std::ofstream Csv;
		Csv.exceptions(std::ios::badbit | std::ios::failbit);
		Csv.open("build/Measurements.csv");
		Csv << "Count,Trial,Operation,Microseconds,Allocations,RequestedBytes,FrameBytes,WorkingSetBytes,"
		       "PrivateBytes\n";
		std::cout << "Element " << sizeof(FElement) << ", Birth " << sizeof(FBirth) << ", Layer "
		          << sizeof(FLayer) << ", Document " << sizeof(FEffectDocument) << ", Command "
		          << sizeof(FCommand) << '\n';
		Hit.Layers.resize(1);
		for (const std::uint32_t Count : {24u, 1000u, 10000u, 100000u})
		{
			std::get<FBurstEmission>(Hit.Layers[0].Emission).BurstCount = Count;
			const std::array<FCommand, 1> Commands{FSet{{"sparks"}, "emit.count", "count", Count / 2}};
			for (int Trial = -5; Trial < 51; ++Trial)
			{
				FEditSession Session({Hit, {}});
				Session.Select({{"sparks"}}).value();
				std::optional<FSimulation> Simulation;
				FFrame Frame;
				const FMeasurement Compile = Measure(
				    [&]()
				    {
					    Simulation = FSimulation::Compile(Session.Document()).value();
				    });
				const FMeasurement First = Measure(
				    [&]()
				    {
					    Frame = Simulation->Evaluate(0.30, Count).value();
				    });
				if (Frame.size() != Count)
				{
					throw std::runtime_error("初回の生存数が違います");
				}
				const FBirth Birth = Frame.front().Birth;
				const FMeasurement Repeat = Measure(
				    [&]()
				    {
					    Frame = Simulation->Evaluate(0.30, Count, std::move(Frame)).value();
				    });
				if (Frame.size() != Count || Frame.front().Birth != Birth)
				{
					throw std::runtime_error("再評価が一致しません");
				}
				const FMeasurement Seek = Measure(
				    [&]()
				    {
					    Frame = Simulation->Evaluate(0.66, Count, std::move(Frame)).value();
				    });
				if (Frame.size() != Count || Frame.front().Birth != Birth ||
				    std::abs(Frame.back().Opacity - 0.5) > 1e-6)
				{
					throw std::runtime_error("時刻変更後の結果が違います");
				}
				PROCESS_MEMORY_COUNTERS_EX Memory{};
				if (!GetProcessMemoryInfo(GetCurrentProcess(),
				                          reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&Memory), sizeof(Memory)))
				{
					throw std::runtime_error("メモリ測定失敗");
				}
				const FMeasurement Edit = Measure(
				    [&]()
				    {
					    Session.Edit(Commands).value();
				    });
				const FMeasurement Undo = Measure(
				    [&]()
				    {
					    Session.Undo().value();
				    });
				if (Session.Document() != Hit)
				{
					throw std::runtime_error("復元失敗");
				}
				const FMeasurement Redo = Measure(
				    [&]()
				    {
					    Session.Redo().value();
				    });
				if (std::get<FBurstEmission>(Session.Document().Layers[0].Emission).BurstCount != Count / 2)
				{
					throw std::runtime_error("やり直し失敗");
				}
				if (Trial >= 0)
				{
					const auto Write = [&](const char* Operation, const FMeasurement& Result)
					{
						Csv << Count << ',' << Trial << ',' << Operation << ',' << Result.Microseconds << ','
						    << Result.Allocations << ',' << Result.Bytes << ','
						    << Frame.capacity() * sizeof(FElement) << ',' << Memory.WorkingSetSize << ','
						    << Memory.PrivateUsage << '\n';
					};
					Write("Compile", Compile);
					Write("First", First);
					Write("Repeat", Repeat);
					Write("Seek", Seek);
					Write("Edit", Edit);
					Write("Undo", Undo);
					Write("Redo", Redo);
				}
			}
		}
	}

	void Scatter(FEffectDocument Hit)
	{
		Hit.Layers.resize(1);
		FEffectLayer& Layer = Hit.Layers[0];
		Layer.Transform.Scale = {1, 1, 1};
		FBurstEmission& Burst = std::get<FBurstEmission>(Layer.Emission);
		Burst.BurstCount = 10000;
		const FFrame Sparks = FSimulation::Compile(Hit).value().Evaluate(0.30, 10000).value();
		Burst.Region = FPlaneRegion{{1, 1}};
		const FFrame Plane = FSimulation::Compile(Hit).value().Evaluate(0.30, 10000).value();
		std::ofstream Csv;
		Csv.exceptions(std::ios::badbit | std::ios::failbit);
		Csv.open("build/Scatter.csv");
		Csv << "X,Y,VelocityX,VelocityY\n";
		for (std::size_t Index = 0; Index < Sparks.size(); ++Index)
		{
			const FVector& P = Plane[Index].Position;
			const FVector& V = Sparks[Index].Birth.Velocity;
			Csv << P[0] << ',' << P[1] << ',' << V[0] << ',' << V[1] << '\n';
		}
	}
}
int main()
{
	const GEE::Core::FEffectDocument Hit =
	    GEE::Persistence::LoadDocument("docs/design/effect-data/hit.gee.json").value().Document;
	GEE::Tests::Benchmark(Hit);
	GEE::Tests::Scatter(Hit);
}
