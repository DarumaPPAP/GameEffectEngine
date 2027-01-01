#include "../Tests.h"
#include "Simulation.h"
#include "EditSession.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <fstream>
#include <iomanip>
#include <limits>
#include <numbers>
#include <string>
#include <utility>
#include <vector>

namespace GEE::Tests
{
	using namespace Core;
	using namespace Application;
	using namespace Editing;
	using namespace Persistence;
	using namespace Simulation;
	namespace
	{
		bool IsNear(double A, double B)
		{
			return std::isfinite(A) && std::isfinite(B) &&
			       std::abs(A - B) <= 1e-6 * std::max({1., std::abs(A), std::abs(B)});
		}

		FFrame At(const FEffectDocument& Document, double Time)
		{
			return FSimulation::Compile(Document).value().Evaluate(Time, 20000).value();
		}

		std::size_t Count(const FFrame& Frame)
		{
			return static_cast<std::size_t>(std::ranges::count_if(Frame,
			                                                      [](const FElement& Element)
			                                                      {
				                                                      return Element.Birth.LayerIndex == 0;
			                                                      }));
		}

		void Record(std::ostream& Stream, const FSimulation& Simulation, double Time, const FFrame& Frame)
		{
			Stream << std::setprecision(17);
			for (const FElement& Element : Frame)
			{
				const FBirth& Birth = Element.Birth;
				Stream << Time << ' ' << Simulation.Layers()[Birth.LayerIndex].Id.Value << ' ' << Birth.Cycle
				       << ' ' << Birth.Ordinal << ' ' << Birth.Time << ' ' << Birth.Life;
				const auto Vector = [&](const FVector& Value)
				{
					for (double Number : Value)
					{
						Stream << ' ' << Number;
					}
				};
				Vector(Birth.Velocity);
				Vector(Element.Position);
				for (const FVector& Column : Element.Basis)
				{
					Vector(Column);
				}
				Vector(Element.RotationDegrees);
				Vector(Element.Scale);
				Vector(Element.Color);
				Stream << ' ' << Element.AgeSeconds << ' ' << Element.LifeRatio << ' ' << Element.Opacity << ' '
				       << Element.Emission << ' ' << Element.RadiusMeters << ' ' << Element.WidthMeters << ' '
				       << Element.AngleDegrees << ' ' << Element.Trim[0] << ' ' << Element.Trim[1] << ' '
				       << Element.DissolveThreshold << '\n';
			}
		}

		void TestHit(const FEffectDocument& Hit, std::ostream* Reference)
		{
			const FSimulation Simulation = FSimulation::Compile(Hit).value();
			const FFrame Start = Simulation.Evaluate(0.30, 25).value();
			const FFrame Fade = Simulation.Evaluate(0.66, 25).value();
			const FFrame Full = Simulation.Evaluate(0.62, 25).value();
			Check(Count(At(Hit, 0.29)) == 0 && Count(Start) == 24 && Count(Full) == 24 && Count(Fade) == 24 &&
			          Count(At(Hit, 0.70)) == 0,
			      "Sim.HitCounts");
			Check(IsNear(Full.at(0).Opacity, 1) && IsNear(Fade.at(0).Opacity, 0.5) &&
			          IsNear(Fade.at(0).LifeRatio, 0.9) && IsNear(Fade.at(0).AgeSeconds, 0.36),
			      "Sim.HitFade");
			Check(IsNear(Start.at(0).Birth.Velocity[0], 1.6327503461116493) &&
			          IsNear(Start.at(0).Birth.Velocity[1], -0.5137320704889737),
			      "Sim.FnvReference");
			Check(IsNear(Fade.back().RadiusMeters, 0.694) &&
			          Simulation.Layers()[Fade.back().Birth.LayerIndex].Id.Value == "ring",
			      "Sim.SecondsAndShape");
			Check(Simulation.Evaluate(0.66, 25).value() == Fade &&
			          Simulation.Evaluate(0.30, 25).value() == Start,
			      "Sim.Seek");
			if (Reference)
			{
				for (double Time : {0., 0.29, 0.30, 0.62, 0.66, 0.70})
				{
					Record(*Reference, Simulation, Time, Simulation.Evaluate(Time, 32).value());
				}
			}
			FEffectDocument Changed = Hit;
			Changed.FramesPerSecond = 30;
			Check(At(Changed, 0.66) == Fade, "Sim.Fps");
			Changed.Seed++;
			Check(At(Changed, 0.30).at(0).Birth.Velocity != Start[0].Birth.Velocity, "Sim.Seed");
			Changed = Hit;
			Changed.Layers.erase(Changed.Layers.begin() + 1);
			std::ranges::reverse(Changed.Layers);
			Check(At(Changed, 0.30).at(0).Birth.Velocity == Start[0].Birth.Velocity, "Sim.IndependentLayer");
			Check(!Simulation.Evaluate(-0.1, 25) && !Simulation.Evaluate(1, 25) &&
			          !Simulation.Evaluate(std::numeric_limits<double>::quiet_NaN(), 25) &&
			          !Simulation.Evaluate(1e20, 25),
			      "Sim.BadTime");
			const std::expected<FFrame, FValidationError> Limited = Simulation.Evaluate(0.3, 24);
			Check(!Limited && Limited.error().Location == "ring" &&
			          Simulation.Evaluate(0.3, 25).value() == Start,
			      "Sim.NoPartialFrame");
		}

		void TestIntegration(const std::filesystem::path& Root)
		{
			const std::filesystem::path File = Root / "integrated.json";
			std::filesystem::copy_file("docs/design/effect-data/hit.gee.json", File);
			FEditSession Session(LoadDocument(File).value());
			Session.SetLock({{"ring"}, {}}, true).value();
			Session.Select({{"sparks"}}).value();
			const FFrame Before = At(Session.Document(), 0.3);
			Session.Edit(std::array<FCommand, 1>{FSet{{"sparks"}, "emit.count", "count", 12u}}).value();
			const FFrame After = At(Session.Document(), 0.3);
			Check(Count(Before) == 24 && Count(After) == 12 &&
			          std::equal(After.begin(), After.begin() + 12, Before.begin()),
			      "Integration.FirstTwelve");
			Session.Undo().value();
			Check(At(Session.Document(), 0.3) == Before, "Integration.Undo");
			Session.Redo().value();
			Check(At(Session.Document(), 0.3) == After, "Integration.Redo");
			Session.Save().value();
			const FEffectDocument Loaded = LoadDocument(File).value().Document;
			Check(At(Loaded, 0.3) == After && At(Loaded, 0.66) == At(Session.Document(), 0.66) &&
			          IsNear(At(Loaded, 0.66).at(0).Opacity, 0.5) && Count(At(Loaded, 0.70)) == 0,
			      "Integration.SaveReload");
		}

		void TestEditTiming(FEffectDocument Hit)
		{
			const FLayerId Sparks{"sparks"};
			FEditSession Session({Hit, {}});
			// 作例のキー列と辞書、編集単位、評価先の対応を一連の操作で確かめる。
			for (const FEffectLayer& Layer : Hit.Layers)
			{
				Session.Select({Layer.LayerId}).value();
				const std::vector<FProperty> Items = Properties(Layer, Session.Scope());
				for (const FEffectTrack& Track : Layer.Tracks)
				{
					const auto Found = std::ranges::find(Items, Track.PropertyId, &FProperty::Id);
					Check(Found != Items.end() && Found->bEditable && Found->bKeyed,
					      "Integration.Dictionary." + Track.PropertyId);
				}
			}
			Session.Select({Sparks}).value();
			const FPutKey Offset{Sparks, "motion.offset.x", "m", ETimeAxis::LifeRatio,
			                     {{"offset"}, 0.5, 2., EInterpolationMode::Linear}};
			FEditSession Keyed({Hit, {}});
			Keyed.Select({Sparks}).value();
			Check(Keyed.Edit(std::array<FCommand, 1>{Offset}) &&
			          IsNear(At(Keyed.Document(), 0.30).front().Position[0], 0.04),
			      "Integration.MotionOffsetBinding");
			const std::array<FCommand, 2> Invalid{
			    FSet{Sparks, "emit.count", "count", 12u}, FSet{Sparks, "emit.life.min", "s", 1e-10}};
			const std::string Request = Session.BeginRequest(EMode::Edit).value();
			Check(!Session.Propose(Request, Invalid) && !Session.Accept(Request) &&
			          Session.Document() == Hit && !Session.UndoCount() && !Session.Revision(),
			      "Integration.InvalidLifeProposal");
			Session.BeginDrag().value();
			Check(!Session.UpdateDrag(Invalid) && Session.Document() == Hit, "Integration.InvalidLifeDrag");
			Session.CancelDrag();
			const FPutKey Near{Sparks, "surface.opacity", "ratio", ETimeAxis::LifeRatio,
			                   {{"near"}, 0.8000000001, 0.3, EInterpolationMode::Linear}};
			Check(!Session.Edit(std::array<FCommand, 1>{Near}) && Session.Document() == Hit &&
			          !Session.UndoCount() && !Session.Revision(), "Integration.RoundedKeyEdit");
			Check(!Session.Edit(std::array<FCommand, 1>{FSet{Sparks, "period", "s", 1e-10}}) &&
			          !Session.Edit(std::array<FCommand, 1>{FSet{Sparks, "end", "s", 0.3000000001}}) &&
			          Session.Document() == Hit, "Integration.RoundedInterval");

			// 保存形式の精度を保ち、修復後に元の入力まで戻せることを確認する。
			Hit.Layers.front().PeriodSeconds = 1e-10;
			FEditSession Legacy({Hit, {}});
			Legacy.Select({Sparks}).value();
			Check(ValidateDocument(Hit) && !FSimulation::Compile(Hit) &&
			          Legacy.Edit(std::array<FCommand, 1>{FSet{Sparks, "period", "s", 0.1}}) &&
			          FSimulation::Compile(Legacy.Document()) && Legacy.Undo() && Legacy.Document() == Hit &&
			          Legacy.Redo() && FSimulation::Compile(Legacy.Document()), "Integration.LegacyPrecision");
		}

		void TestEmission(FEffectDocument Hit)
		{
			Hit.DurationSeconds = 2;
			Hit.Layers.resize(1);
			FEffectLayer& Layer = Hit.Layers[0];
			Layer.StartTimeSeconds = 0;
			Layer.PeriodSeconds = 1;
			Layer.Emission = FRateEmission{10, FPointRegion{}, {0.4, 0.4}, {1, 2}};
			const FFrame Stopped = At(Hit, 1.1);
			Check(Stopped.size() == 2 && Stopped.at(0).Birth.Time == 800000000 &&
			          Stopped.at(1).Birth.Time == 900000000 && At(Hit, 1.3).empty(),
			      "Sim.RateSurvival");
			Layer.EndTimeSeconds = 2;
			const FFrame Periodic = At(Hit, 1.1);
			Check(Periodic.size() == 4 && Periodic.at(2).Birth.Time == 1000000000 &&
			          Periodic.at(2).Birth.Cycle == 1 && Periodic.at(2).Birth.Ordinal == 0 &&
			          Periodic.at(3).Birth.Time == 1100000000,
			      "Sim.PreviousCycle");
			const FSimulation Loop = FSimulation::Compile(Hit).value();
			FFrame Playing;
			for (int Frame = 0; Frame <= 33; ++Frame)
			{
				Playing = Loop.Evaluate(Frame / 30., 10, std::move(Playing)).value();
			}
			Check(Playing == Periodic && Loop.Evaluate(1.9, 10) && Loop.Evaluate(1.1, 10).value() == Playing,
			      "M6.RateSeek");
			FRateEmission& Rate = std::get<FRateEmission>(Layer.Emission);
			Rate.ParticlesPerSecond = 0;
			Check(At(Hit, 0).empty(), "Sim.ZeroRate");
			Rate.ParticlesPerSecond = 1e9 + 1;
			Check(!FSimulation::Compile(Hit), "Sim.IndistinguishableRate");
			Rate.ParticlesPerSecond = 3;
			Rate.LifeSeconds = {1e-9, 1e-9};
			Check(At(Hit, 0.333333333).size() == 1 && At(Hit, 0.333333334).empty(), "Sim.Nanosecond");
			Rate.LifeSeconds = {1e-10, 1e-10};
			Check(!FSimulation::Compile(Hit), "Sim.ZeroRoundedLife");
			Layer.Emission = FSingleEmission{};
			Layer.EndTimeSeconds = 1.5;
			Check(At(Hit, 1).at(0).Birth.Cycle == 1 && IsNear(At(Hit, 1.25).at(0).LifeRatio, 0.5) &&
			          At(Hit, 1.5).empty(),
			      "Sim.SinglePeriod");
			Layer.PeriodSeconds = 1e-10;
			Check(!FSimulation::Compile(Hit), "Sim.ZeroRoundedPeriod");
			Layer.PeriodSeconds = 0.2;
			Layer.Emission = FBurstEmission{2, FPointRegion{}, {0.4, 0.4}, {0, 0}};
			Check(At(Hit, 0.2).size() == 4 && At(Hit, 0.4).size() == 4 && At(Hit, 1.5).size() == 4 &&
			          At(Hit, 1.8).empty(),
			      "Sim.BurstPeriod");
			std::get<FBurstEmission>(Layer.Emission).BurstCount = UINT32_MAX;
			Check(!FSimulation::Compile(Hit).value().Evaluate(0.2, 100000), "Sim.Capacity");
		}
		void TestRibbons(FEffectDocument Hit)
		{
			Hit.DurationSeconds = 3;
			Hit.Layers.resize(3);
			for (FEffectLayer& Layer : Hit.Layers)
			{
				Layer.StartTimeSeconds = 0;
				Layer.EndTimeSeconds = 3;
				Layer.Emission = FSingleEmission{};
				Layer.Motion = {};
				Layer.Transform = {{}, {}, {1, 1, 1}};
				Layer.Tracks.clear();
				Layer.bIsVisible = false;
			}
			FEffectLayer& Tail = Hit.Layers[0];
			FEffectLayer& Target = Hit.Layers[1];
			FEffectLayer& Parent = Hit.Layers[2];
			Parent.LayerId.Value = "anchor";
			Parent.Name = "親";
			Parent.Shape = Target.Shape;
			Target.ParentLayerId = Parent.LayerId;
			Parent.Tracks = {{"transform.position.x", ETimeAxis::Seconds,
			                  {{{"a"}, 0, 0, EInterpolationMode::Linear}, {{"b"}, 1, 1}}},
			                 {"transform.position.y", ETimeAxis::Seconds,
			                  {{{"a"}, 1, 0, EInterpolationMode::Linear}, {{"b"}, 2, 1}}}};
			Tail.bIsVisible = true;
			Tail.Shape = FRibbonShape{0.1, ERibbonUV::Stretch, 0.2,
			                          FRibbonHistory{Target.LayerId, EHistoryLimit::Seconds, 1}};
			FRibbonShape& Ribbon = std::get<FRibbonShape>(Tail.Shape);
			const FSimulation Simulation = FSimulation::Compile(Hit).value();
			FFrame Forward;
			for (int Frame = 0; Frame <= 90; ++Frame)
			{
				Forward = Simulation.Evaluate(Frame / 60., 200, std::move(Forward)).value();
			}
			const std::vector<FVector>& Points = Forward.at(0).RibbonPoints;
			Check(Points.size() == 121 && Points.front() == FVector{0.5, 0, 0} &&
			          Points[60] == FVector{1, 0, 0} && Points.back() == FVector{1, 0.5, 0},
			      "M6.HistoryCorner");
			Check(Simulation.Evaluate(2, 200) && Simulation.Evaluate(1.5, 200).value() == Forward &&
			          !Simulation.Evaluate(1.5, 121), "M6.SeekAndBudget");
			Ribbon.Source = FRibbonHistory{Target.LayerId, EHistoryLimit::Meters, 0.503};
			const FFrame Clipped = At(Hit, 1.5);
			Check(IsNear(Clipped.front().RibbonPoints.front()[0], 0.997), "M6.Distance");
			Parent.Tracks[0].Keys[1].Time = 1.003;
			Ribbon.Source = FRibbonHistory{Target.LayerId, EHistoryLimit::Seconds, 0.007};
			Check(At(Hit, 1.007).front().RibbonPoints.size() == 3, "M6.ParentKeyBetweenSamples");
			Target.Transform.PositionMeters = {2, 0, 0};
			Parent.Tracks.push_back({"transform.rotation.z", ETimeAxis::Seconds,
			                         {{{"a"}, 1, 0, EInterpolationMode::Linear}, {{"b"}, 2, 90}}});
			Ribbon.Source = FRibbonHistory{Target.LayerId, EHistoryLimit::Seconds, 1};
			const FFrame Turn = At(Hit, 2);
			Check(IsNear(Turn.front().RibbonPoints.front()[0], 2 + 1 / 1.003) &&
			          IsNear(Turn.front().RibbonPoints.back()[1], 3), "M6.WorldHistory");
			Ribbon.Source = FRibbonEnds{Parent.LayerId, Target.LayerId, 0.4};
			const FFrame Bolt = At(Hit, 2);
			const std::vector<FVector>& Ends = Bolt.front().RibbonPoints;
			Check(Ends.front() == FVector{1, 1, 0} && IsNear(Ends.back()[0], 1) && IsNear(Ends.back()[1], 3) &&
			          Ends.size() > 2 && !IsNear(Ends[1][0], 1) && At(Hit, 2) == Bolt &&
			          IsNear(At(Hit, 1).front().RibbonPoints.back()[1], 0), "M6.FixedEndpoints");
			Ribbon.Source = FRibbonPath{{{0, 0, 0}, {0, 0, 0}, {3, 0, 0}, {3, 1, 0}}, {0.25, 1}};
			Tail.Tracks = {{"shape.source.trim.end", ETimeAxis::LifeRatio,
			                {{{"a"}, 0, 0.75, EInterpolationMode::Linear}, {{"b"}, 1, 1}}}};
			const FFrame Cut = At(Hit, 1.5);
			Check(Cut.front().RibbonPoints == std::vector<FVector>{{1, 0, 0}, {3, 0, 0}, {3, 0.5, 0}},
			      "M6.Trim");
			Tail.Tracks.clear();
			std::get<FRibbonPath>(Ribbon.Source).Trim = {0, 1};
			const FSimulation FullPath = FSimulation::Compile(Hit).value();
			FFrame Full = FullPath.Evaluate(1.5, 5).value();
			Check(Full.front().RibbonPoints == std::vector<FVector>{{0, 0, 0}, {3, 0, 0}, {3, 1, 0}} &&
			          !FullPath.Evaluate(1.5, 4) &&
			          FullPath.Evaluate(1.5, 5, std::move(Full)).value() == At(Hit, 1.5),
			      "M6.FullPathAndBudget");
		}

		void TestCurves(FEffectDocument Hit)
		{
			Hit.Layers.erase(Hit.Layers.begin());
			Hit.Layers.resize(1);
			FEffectLayer& Layer = Hit.Layers.front();
			FEffectTrack& Track = Layer.Tracks[0];
			Track.PropertyId = "transform.rotation.z";
			FEffectKey& First = Track.Keys[0];
			FEffectKey& Last = Track.Keys[1];
			First.Time = 0.2;
			Last.Time = 0.8;
			First.Value = 0;
			Last.Value = 720;
			First.Interpolation = EInterpolationMode::Hold;
			Check(IsNear(At(Hit, 0.1).front().Basis[0][0], 1) && IsNear(At(Hit, 0.6).front().Basis[0][0], 1),
			      "Sim.Hold");
			First.Interpolation = EInterpolationMode::Linear;
			Check(IsNear(At(Hit, 0.275).front().Basis[0][1], 1), "Sim.Unwrapped");
			Track.PropertyId = "surface.emission";
			First.Interpolation = EInterpolationMode::Hold;
			Check(At(Hit, 0.799999999).front().Emission == 0 && At(Hit, 0.8).front().Emission == 720 &&
			          At(Hit, 0.9).front().Emission == 720,
			      "Sim.KeyBoundary");
			First.Interpolation = EInterpolationMode::Bezier;
			First.Handles = std::array{std::array{0., 240.}, std::array{0., 480.}};
			// x(t)=t³、y(t)=720t。時間比1/8のときパラメータは1/2。
			Check(IsNear(At(Hit, 0.275).front().Emission, 360), "Sim.BezierTime");
			Last.Time = 0.2000000001;
			Check(!FSimulation::Compile(Hit), "Sim.RoundedKeys");
		}

		void TestMotion(FEffectDocument Hit)
		{
			Hit.Layers.resize(2);
			FEffectLayer& Sparks = Hit.Layers[0];
			Sparks.StartTimeSeconds = 0;
			Sparks.Transform.Scale = {1, 1, 1};
			FBurstEmission& Burst = std::get<FBurstEmission>(Sparks.Emission);
			Burst.BurstCount = 1;
			Burst.SpeedMetersPerSecond = {2, 2};
			Burst.LifeSeconds = {1, 1};
			Burst.Direction = EDirection::Up;
			Sparks.Motion.Acceleration = {0, -4, 0};
			Sparks.Motion.SpinDegreesPerSecond = {0, 0, 90};
			Sparks.Motion.Scale = FVector{1, 1, 1};
			Sparks.Tracks.push_back({"motion.scale.x",
			                         ETimeAxis::LifeRatio,
			                         {{{"a"}, 0, 1, EInterpolationMode::Linear}, {{"b"}, 1, 3}}});
			Sparks.Tracks.push_back({"surface.color.g",
			                         ETimeAxis::LifeRatio,
			                         {{{"a"}, 0, 1, EInterpolationMode::Linear}, {{"b"}, 1, 0}}});
			const FElement Element = At(Hit, 0.5).front();
			Check(IsNear(Element.Position[1], 0.5) && IsNear(Element.RotationDegrees[2], 45) &&
			          IsNear(Element.Scale[0], 2) && IsNear(Element.Color[1], 0.5),
			      "Sim.Ballistic");
			Check(At(Hit, 0.25).front().TravelDirection[1] > 0 &&
			          Element.TravelDirection == FVector{} && At(Hit, 0.75).front().TravelDirection[1] < 0 &&
			          At(Hit, 0.75).front().Birth.Velocity[1] == 2, "Sim.VelocityReversal");
			Sparks.Motion.Drag = 1e-12;
			Check(IsNear(At(Hit, 0.5).front().Position[1], 0.5), "Sim.SmallDrag");
			Sparks.Motion.Drag = std::numeric_limits<double>::denorm_min();
			Check(IsNear(At(Hit, 0.6).front().Position[1], 0.48), "Sim.SubnormalDrag");
			Sparks.Motion.Drag = 2;
			Check(IsNear(At(Hit, 0.5).front().Position[1], 2 * (1 - std::exp(-1.)) - 1), "Sim.Drag");
			FEffectLayer& Parent = Hit.Layers[1];
			Parent.bIsVisible = false;
			Parent.Tracks[0].PropertyId = "transform.position.x";
			Parent.Tracks[0].Keys[0].Value = 0;
			Sparks.ParentLayerId = Parent.LayerId;
			Check(At(Hit, 0.5).size() == 1 && At(Hit, 0.5).front().Position[0] == 0, "Sim.World");
			Burst.Space = EEmissionSpace::Follow;
			Check(IsNear(At(Hit, 0.5).front().Position[0], 0.5), "Sim.FollowHiddenParent");
			const FSimulation Follow = FSimulation::Compile(Hit).value();
			const FFrame MovingParent = Follow.Evaluate(0.5, 8).value();
			Check(MovingParent.front().TravelDirection[0] > 0 && MovingParent.front().TravelDirection[1] < 0 &&
			          Follow.Evaluate(0.8, 8) && Follow.Evaluate(0.5, 8).value() == MovingParent,
			      "Sim.VelocityFollowSeek");
			FEffectDocument Continuous = Hit;
			Continuous.Layers[0].Emission = FRateEmission{2, FPointRegion{}, {1, 1}, {0, 0},
			                                             EDirection::Up, EEmissionSpace::World};
			const FFrame Moving = At(Continuous, 0.5);
			Check(Moving.size() == 2 && IsNear(Moving[0].Position[0], 0) &&
			          IsNear(Moving[1].Position[0], 0.5), "Sim.RateAnimatedParent");
			Continuous.Layers[1].Tracks.clear();
			Continuous.Layers[1].Transform.PositionMeters[0] = 3;
			const FFrame Fixed = At(Continuous, 0.5);
			std::get<FRateEmission>(Continuous.Layers[0].Emission).Space = EEmissionSpace::Follow;
			Check(Fixed.size() == 2 && IsNear(Fixed[0].Position[0], 3) && Fixed == At(Continuous, 0.5),
			      "Sim.RateStaticParent");
			Sparks.Motion.Path = std::vector<FVector>{{1, 0, 0}, {1, 0, 0}, {3, 0, 0}, {3, 2, 0}};
			Sparks.Motion.Progress = 0.5;
			Check(IsNear(At(Hit, 0.5).front().Position[0], 2.5), "Sim.ArcLength");
			Sparks.Transform.Scale[0] = std::numeric_limits<double>::max();
			Check(!FSimulation::Compile(Hit).value().Evaluate(0.5, 100), "Sim.NonFiniteResult");
		}

		void TestRegions(FEffectDocument Hit)
		{
			Hit.Layers.resize(1);
			FEffectLayer& Layer = Hit.Layers[0];
			Layer.Transform.Scale = {1, 1, 1};
			FBurstEmission& Burst = std::get<FBurstEmission>(Layer.Emission);
			Burst.BurstCount = 256;
			Burst.LifeSeconds = {0.1, 0.6};
			Burst.Region = FCircleRegion{2};
			const FFrame Circle = At(Hit, 0.3);
			Check(std::ranges::all_of(Circle,
			                          [](const FElement& Element)
			                          {
				                          const FVector& P = Element.Position;
				                          return IsNear(std::hypot(P[0], P[1]), 2) && P[2] == 0 &&
				                                 Element.Birth.Life >= 100000000 &&
				                                 Element.Birth.Life <= 600000000;
			                          }),
			      "Sim.Circle");
			Burst.Region = FPlaneRegion{{2, 4}};
			Check(std::ranges::all_of(At(Hit, 0.3),
			                          [](const FElement& Element)
			                          {
				                          const FVector& P = Element.Position;
				                          return std::abs(P[0]) <= 1 && std::abs(P[1]) <= 2 && P[2] == 0;
			                          }),
			      "Sim.Plane");
			Burst.Region = FSphereRegion{1};
			Check(std::ranges::all_of(At(Hit, 0.3),
			                          [](const FElement& Element)
			                          {
				                          const FVector& P = Element.Position;
				                          return std::hypot(P[0], P[1], P[2]) <= 1;
			                          }),
			      "Sim.Sphere");
			Burst.Region = FConeRegion{1, 2};
			Check(std::ranges::all_of(At(Hit, 0.3),
			                          [](const FElement& Element)
			                          {
				                          const FVector& P = Element.Position;
				                          return P[1] <= 2 && std::hypot(P[0], P[2]) <= P[1] / 2;
			                          }),
			      "Sim.Cone");
		}

		void TestDistribution(FEffectDocument Hit)
		{
			Hit.Layers.resize(1);
			Hit.Layers[0].Transform.Scale = {1, 1, 1};
			FBurstEmission& Burst = std::get<FBurstEmission>(Hit.Layers[0].Emission);
			Burst.BurstCount = 10000;
			Burst.Region = FPlaneRegion{{1, 1}};
			std::array<int, 100> Bins{};
			int Diagonal = 0;
			for (const FElement& Element : At(Hit, 0.30))
			{
				const FVector& Point = Element.Position;
				const std::size_t X = static_cast<std::size_t>((Point[0] + 0.5) * 10);
				const std::size_t Y = static_cast<std::size_t>((Point[1] + 0.5) * 10);
				++Bins.at(10 * X + Y);
				if (std::abs(Point[0] - Point[1]) < 0.01)
				{
					++Diagonal;
				}
			}
			// 固定のシード・通番に対して、別計算した整数個数を照合する。
			Check(Diagonal == 216 && std::ranges::min(Bins) == 58 && std::ranges::max(Bins) == 127,
			      "Sim.RegionCorrelation");
			Burst.Region = FSphereRegion{1};
			const std::ptrdiff_t Inner =
			    std::ranges::count_if(At(Hit, 0.30),
			                          [](const FElement& Element)
			                          {
				                          const FVector& Point = Element.Position;
				                          return std::hypot(Point[0], Point[1], Point[2]) < 0.5;
			                          });
			Burst.Region = FConeRegion{1, 1};
			const std::ptrdiff_t Lower = std::ranges::count_if(At(Hit, 0.30),
			                                                   [](const FElement& Element)
			                                                   {
				                                                   return Element.Position[1] < 0.5;
			                                                   });
			Check(Inner == 1213 && Lower == 1213, "Sim.RegionVolume");
		}

		void TestRandom(FEffectDocument Hit)
		{
			Hit.Layers.resize(1);
			FBurstEmission& Burst = std::get<FBurstEmission>(Hit.Layers[0].Emission);
			Burst.BurstCount = 10000;
			const FFrame Frame = At(Hit, 0.30);
			std::array<int, 10> Speed{};
			std::array<int, 10> Direction{};
			bool bInRange = Frame.size() == 10000;
			for (const FElement& Element : Frame)
			{
				const FVector& V = Element.Birth.Velocity;
				const double Length = std::hypot(V[0], V[1]);
				if (Length < 1 - 1e-12 || Length >= 2 || V[2] != 0)
				{
					bInRange = false;
					break;
				}
				++Speed.at(static_cast<std::size_t>(std::max(0., Length - 1) * 10));
				const double Angle = std::atan2(V[1], V[0]) / (2 * std::numbers::pi);
				++Direction.at(static_cast<std::size_t>((Angle < 0 ? Angle + 1 : Angle) * 10) % 10);
			}
			Check(bInRange && Speed == std::array{994, 985, 1027, 969, 1005, 1054, 973, 1012, 983, 998} &&
			          Direction == std::array{973, 1031, 1007, 967, 982, 993, 980, 992, 1042, 1033},
			      "Sim.RandomHistogram");
		}
	}

	void TestSimulation(const std::filesystem::path& Root, bool bReference)
	{
		const FEffectDocument Hit = LoadDocument("docs/design/effect-data/hit.gee.json").value().Document;
		std::ofstream Reference;
		if (bReference)
		{
			Reference.exceptions(std::ios::failbit | std::ios::badbit);
			Reference.open("build/Reference.txt");
		}
		TestHit(Hit, bReference ? &Reference : nullptr);
		TestIntegration(Root);
		TestEditTiming(Hit);
		TestEmission(Hit);
		TestRibbons(Hit);
		TestCurves(Hit);
		TestMotion(Hit);
		TestRegions(Hit);
		TestDistribution(Hit);
		TestRandom(Hit);
	}
}
