#include "Composition.h"
#include <QPainter>
#include <QMouseEvent>
#include <QTransform>
#include <numbers>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>
#include <expected>
#include <utility>
#include <variant>
#ifdef GEE_GPU_PREVIEW
#include <QCoreApplication>
#include <QFile>
#include <QVariant>
#include <QPlatformSurfaceEvent>
#include <numeric>
#endif

namespace GEE::Editor
{
	using namespace Simulation;

	namespace
	{
		// 正面は+Z側。透視除算前の座標を保持し、平面内でも奥行きを補間する。
		struct FCamera
		{
			static constexpr double Distance = 4.5;
			static constexpr double Near = 0.05;
			double CosYaw;
			double SinYaw;
			double CosPitch;
			double SinPitch;

			FCamera(double Yaw, double Pitch)
			    : CosYaw(std::cos(Yaw)), SinYaw(std::sin(Yaw)),
			      CosPitch(std::cos(Pitch)), SinPitch(std::sin(Pitch))
			{
			}

			FVector Rotate(const FVector& V) const
			{
				const double Z = SinYaw * V[0] + CosYaw * V[2];
				return {CosYaw * V[0] - SinYaw * V[2], CosPitch * V[1] - SinPitch * Z,
				        SinPitch * V[1] + CosPitch * Z};
			}

			void DrawFloor(QPainter& Painter, double Unit) const
			{
				const auto Line = [&](FVector A, FVector B, QColor Color)
				{
					A = Rotate(A);
					B = Rotate(B);
					if (A[2] > B[2])
					{
						std::swap(A, B);
					}
					constexpr double Limit = Distance - Near;
					if (A[2] >= Limit)
					{
						return;
					}
					if (B[2] > Limit)
					{
						const double T = (Limit - A[2]) / (B[2] - A[2]);
						B = {std::lerp(A[0], B[0], T), std::lerp(A[1], B[1], T), Limit};
					}
					Painter.setPen(QPen(Color, 1));
					Painter.drawLine(QPointF(A[0], -A[1]) * (Unit * Distance / (Distance - A[2])),
					    QPointF(B[0], -B[1]) * (Unit * Distance / (Distance - B[2])));
				};
				constexpr double Extent = 10;
				for (int I = -40; I <= 40; ++I)
				{
					const double P = I * 0.25;
					const QColor Tint = I % 4 == 0 ? QColor("#353e50") : QColor("#1d2431");
					Line({-Extent, 0, P}, {Extent, 0, P}, I == 0 ? QColor("#a5525c") : Tint);
					Line({P, 0, -Extent}, {P, 0, Extent}, I == 0 ? QColor("#4377b9") : Tint);
				}
			}

			void DrawAxes(QPainter& Painter, QPointF Origin) const
			{
				Painter.save();
				Painter.translate(Origin);
				Painter.setCompositionMode(QPainter::CompositionMode_SourceOver);
				const auto Axis = [&](FVector V, const QColor& Color, const QString& Label)
				{
					const FVector Direction = Rotate(V);
					const QPointF Offset(Direction[0], -Direction[1]);
					Painter.setPen(QPen(Color, 2));
					Painter.drawLine(QPointF(), Offset * 23);
					Painter.drawText(QRectF(Offset * 32 - QPointF(8, 9), QSizeF(16, 18)), Qt::AlignCenter, Label);
				};
				Axis({1, 0, 0}, QColor("#ff8182"), "X");
				Axis({0, 1, 0}, QColor("#84d59a"), "Y");
				Axis({0, 0, 1}, QColor("#72b3ff"), "Z");
				Painter.restore();
			}
		};

		// 粒の追加回転はローカルのX、Y、Zの順。発生元の基底は親の変形を含む。
		FVector WorldVector(const FElement& E, const FVector& V)
		{
			FVector Result{};
			for (std::size_t I = 0; I < 3; ++I)
			{
				Result[I] = E.Basis[0][I] * V[0] + E.Basis[1][I] * V[1] + E.Basis[2][I] * V[2];
			}
			return Result;
		}

		QTransform ProjectPlane(const FCamera& Camera, const FElement& E, const FVector& Position, double Scale)
		{
			constexpr double Radians = std::numbers::pi / 180;
			const double Cx = std::cos(E.RotationDegrees[0] * Radians);
			const double Sx = std::sin(E.RotationDegrees[0] * Radians);
			const double Cy = std::cos(E.RotationDegrees[1] * Radians);
			const double Sy = std::sin(E.RotationDegrees[1] * Radians);
			const double Cz = std::cos(E.RotationDegrees[2] * Radians);
			const double Sz = std::sin(E.RotationDegrees[2] * Radians);
			const FVector X = Camera.Rotate(WorldVector(E, {Cz * Cy, Sz * Cy, -Sy}));
			const FVector Y = Camera.Rotate(WorldVector(E, {Cz * Sy * Sx - Sz * Cx, Sz * Sy * Sx + Cz * Cx, Cy * Sx}));
			const double Depth = FCamera::Distance - Position[2];
			return QTransform(X[0] * E.Scale[0] * Scale, -X[1] * E.Scale[0] * Scale, -X[2] * E.Scale[0] / Depth,
			                  Y[0] * E.Scale[1] * Scale, -Y[1] * E.Scale[1] * Scale, -Y[2] * E.Scale[1] / Depth,
			                  Position[0] * Scale, -Position[1] * Scale, 1.);
		}

		void DrawGuides(QPainter& Painter, const FCamera& Camera, const QRectF& View, double Unit,
		                bool bGrid, bool bPerspective)
		{
			Painter.setClipRect(View);
			Painter.fillRect(View, QColor("#090b11"));
			Painter.setRenderHint(QPainter::Antialiasing);
			if (bGrid && bPerspective)
			{
				Camera.DrawFloor(Painter, Unit);
			}
			else if (bGrid)
			{
				Painter.setPen(QColor("#191d26"));
				for (int I = -12; I <= 12; ++I)
				{
					const double P = I * Unit / 4;
					Painter.drawLine(QLineF(P, View.top(), P, View.bottom()));
					Painter.drawLine(QLineF(View.left(), P, View.right(), P));
				}
			}
		}
	}

	void FComposition::SetPerspective(bool bEnabled)
	{
		bPerspective = bEnabled;
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		update();
	}

	void FComposition::ResetCamera()
	{
		Yaw = InitialYaw;
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		Pitch = InitialPitch;
		update();
	}

	void FComposition::mousePressEvent(QMouseEvent* Event)
	{
		Previous = Event->position();
	}

	void FComposition::mouseMoveEvent(QMouseEvent* Event)
	{
		if (bPerspective && Event->buttons().testFlag(Qt::LeftButton))
		{
			const QPointF Delta = Event->position() - Previous;
			Previous = Event->position();
			constexpr double RadiansPerPixel = 0.008;
			Yaw -= Delta.x() * RadiansPerPixel;
#ifdef GEE_GPU_PREVIEW
			Guides = {};
#endif
			Pitch = std::clamp(Pitch + Delta.y() * RadiansPerPixel, -1.52, 1.52);
			update();
		}
	}

	void FComposition::mouseDoubleClickEvent(QMouseEvent* Event)
	{
		Previous = Event->position();
		if (bPerspective && Event->button() == Qt::LeftButton)
		{
			ResetCamera();
		}
	}

	void FComposition::SetDocument(const Core::FEffectDocument& Document)
	{
		Aspect = static_cast<double>(Document.Resolution[0]) / Document.Resolution[1];
		Frame.clear();
		Compiled.reset();
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		std::expected<FSimulation, Core::FValidationError> Result = FSimulation::Compile(Document);
		if (Result)
		{
			Compiled.emplace(std::move(*Result));
			bError = false;
		}
		else
		{
			bError = true;
		}
	}

	void FComposition::Seek(double TimeSeconds)
	{
#ifdef GEE_GPU_PREVIEW
		const bool bPreviousError = bError;
#endif
		if (Compiled)
		{
			// 操作確認用のCPUプレビューに割り当てる候補数。作品の保存上限にはしない。
			constexpr std::size_t PreviewCapacity = 100000;
			std::expected<FFrame, Core::FValidationError> Result = Compiled->Evaluate(TimeSeconds, PreviewCapacity, std::move(Frame));
			if (Result)
			{
				Frame = std::move(*Result);
				bError = false;
			}
			else
			{
				Frame.clear();
				bError = true;
			}
		}
#ifdef GEE_GPU_PREVIEW
		if (bPreviousError != bError)
		{
			Guides = {};
		}
#endif
		update();
	}

	void FComposition::SetErrorText(const QString& Text)
	{
		ErrorText = Text;
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		update();
	}

	void FComposition::SetZoom(double Scale)
	{
		Zoom = Scale;
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		update();
	}

	void FComposition::SetGrid(bool bEnabled)
	{
		bGrid = bEnabled;
#ifdef GEE_GPU_PREVIEW
		Guides = {};
#endif
		update();
	}

#ifdef GEE_GPU_PREVIEW
	void FComposition::SetBackend(const QString& Name)
	{
		Backend = Name;
		if (!Backend.isEmpty())
		{
			setAttribute(Qt::WA_NativeWindow);
			setAttribute(Qt::WA_PaintOnScreen);
			setAttribute(Qt::WA_NoSystemBackground);
			setAttribute(Qt::WA_OpaquePaintEvent);
		}
	}

	QPaintEngine* FComposition::paintEngine() const
	{
		return Backend.isEmpty() ? QWidget::paintEngine() : nullptr;
	}

	bool FComposition::event(QEvent* Event)
	{
		if (Renderer && (Event->type() == QEvent::WinIdChange ||
		    (Event->type() == QEvent::PlatformSurface &&
		     static_cast<QPlatformSurfaceEvent*>(Event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)))
		{
			Renderer.reset();
			Guides = {};
		}
		return QWidget::event(Event);
	}

	void FComposition::PaintGpu()
	{
		using namespace Rendering;
		const double Ratio = devicePixelRatioF();
		const QSize Pixels = size() * Ratio;
		if (bFailed || Pixels.isEmpty() || !isVisible() || window()->isMinimized())
		{
			return;
		}
		const auto Report = [this](EPreviewResult Result)
		{
			if (Result != EPreviewResult::Ready)
			{
				bFailed = true;
				Renderer.reset();
			}
			setProperty("RenderStatus", int(Result));
		};
		if (!Renderer)
		{
			void* Handle = reinterpret_cast<void*>(winId());
			Renderer = std::make_unique<FPreviewRenderer>();
			QFile File(QCoreApplication::applicationDirPath() + "/Preview.hlsl");
			if (!File.open(QIODevice::ReadOnly))
			{
				Report(EPreviewResult::Shader);
				return;
			}
			const QByteArray Source = File.readAll();
			const EPreviewResult Result = Renderer->Open(Handle, Backend.toStdString(),
			    Source.constData(), Pixels.width(), Pixels.height());
			if (Result != EPreviewResult::Ready)
			{
				Report(Result);
				return;
			}
			setProperty("GpuAdapter", QString::fromUtf8(Renderer->AdapterName().data()));
		}
		const double Height = Zoom * std::min(height() - 24., (width() - 24.) / Aspect);
		const double Unit = Height * .36;
		const FCamera Camera(Yaw, Pitch);
		const QRectF View(-Height * Aspect / 2, -Height / 2, Height * Aspect, Height);
		const bool bRefresh = Guides.size() != Pixels || Guides.devicePixelRatio() != Ratio;
		if (bRefresh)
		{
			Guides = QImage(Pixels, QImage::Format_RGBA8888);
			if (Guides.isNull())
			{
				Report(EPreviewResult::Resource);
				return;
			}
			Guides.setDevicePixelRatio(Ratio);
			QPainter Painter(&Guides);
			Painter.fillRect(rect(), QColor("#131416"));
			if (bError)
			{
				Painter.setPen(QColor("#ffb570"));
				Painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, ErrorText);
			}
			else
			{
				Painter.translate(width() * .5, height() * .5);
				DrawGuides(Painter, Camera, View, Unit, bGrid, bPerspective);
				if (bPerspective)
				{
					Painter.setClipping(false);
					Camera.DrawAxes(Painter, QPointF(width() * .5 - 48, 50 - height() * .5));
				}
			}
		}
		Instances.clear();
		Batches.clear();
		const double ToX = 2. / width();
		const double ToY = -2. / height();
		const auto Project = [&](const FElement& E)
		{
			return bPerspective ? Camera.Rotate(E.Position) : E.Position;
		};
		// 層は背面から、同じ層は奥から手前へ。同距離なら評価時の周期・通番順を保つ。
		for (std::size_t End = bError ? 0 : Frame.size(); End > 0;)
		{
			const std::size_t Index = Frame[End - 1].Birth.LayerIndex;
			std::size_t Begin = End - 1;
			while (Begin && Frame[Begin - 1].Birth.LayerIndex == Index)
			{
				--Begin;
			}
			Order.resize(End - Begin);
			std::iota(Order.begin(), Order.end(), Begin);
			if (bPerspective)
			{
				const auto Behind = [&](std::size_t A, std::size_t B)
				{
					const double Left = Project(Frame[A])[2];
					const double Right = Project(Frame[B])[2];
					return Left == Right ? A < B : Left < Right;
				};
				if (!std::ranges::is_sorted(Order, Behind))
				{
					std::ranges::sort(Order, Behind);
				}
			}
			const FLayer& Layer = Compiled->Layers()[Index];
			const bool bAdditive = Layer.Surface.Blend == Core::EBlendMode::Additive;
			for (const std::size_t I : Order)
			{
				const FElement& E = Frame[I];
				const FVector Position = Project(E);
				const double Depth = FCamera::Distance - Position[2];
				if (bPerspective && Depth <= FCamera::Near)
				{
					continue;
				}
				const double Scale = bPerspective ? Unit * FCamera::Distance / Depth : Unit;
				QPointF Center(Position[0] * Scale, -Position[1] * Scale);
				QPointF X;
				QPointF Y;
				double Wx = 0;
				double Wy = 0;
				float Kind = 0;
				float Inner = 0;
				const auto Fixed = [&](double Radius)
				{
					const QTransform M = ProjectPlane(Camera, E, Position, Scale);
					X = QPointF(M.m11(), M.m12()) * Radius;
					Y = QPointF(M.m21(), M.m22()) * Radius;
					Wx = M.m13() * Radius;
					Wy = M.m23() * Radius;
				};
				const double Size = Scale * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1],
				                                                       bPerspective ? E.Basis[0][2] : 0.);
				if (const Core::FArcShape* Arc = std::get_if<Core::FArcShape>(&Layer.Shape))
				{
					const bool bRing = Arc->Kind == Core::EArcKind::Ring;
					const double Half = bRing ? E.WidthMeters * .5 : 0;
					const double Radius = E.RadiusMeters + Half;
					if (Radius <= 0)
					{
						continue;
					}
					Kind = bRing ? 2.f : 1.f;
					Inner = float(std::max(0., (E.RadiusMeters - Half) / Radius));
					if (bPerspective)
					{
						Fixed(Radius);
					}
					else
					{
						X.setX(Size * Radius);
						Y.setY(Size * Radius);
					}
				}
				else if (const Core::FPlaneShape* Plane = std::get_if<Core::FPlaneShape>(&Layer.Shape))
				{
					if (bPerspective && Plane->Facing == Core::EFacing::Fixed)
					{
						Fixed(.5);
					}
					else if (bPerspective && Plane->Facing == Core::EFacing::Camera)
					{
						X.setX(Size * .5);
						Y.setY(Scale * E.Scale[1] * std::hypot(E.Basis[1][0], E.Basis[1][1], E.Basis[1][2]) * .5);
					}
					else
					{
						Kind = 3;
						FVector V = E.Birth.Velocity;
						if (bPerspective)
						{
							V = Camera.Rotate(WorldVector(E, V));
							V[0] += Position[0] * V[2] / Depth;
							V[1] += Position[1] * V[2] / Depth;
						}
						const double Speed = std::hypot(V[0], V[1]);
						const QPointF Axis = Speed > 0 ? QPointF(V[0], -V[1]) / Speed : QPointF(0, -1);
						X = Axis * (Size * Plane->Stretch * .5);
						Y = QPointF(-Axis.y(), Axis.x()) * std::max(.5, Size * .75);
						Center -= X;
					}
				}
				else
				{
					continue;
				}
				if (Batches.empty() || Batches.back().bAdditive != bAdditive)
				{
					Batches.push_back({std::uint32_t(Instances.size()), 0, bAdditive});
				}
				++Batches.back().Count;
				Instances.push_back({{float(Center.x() * ToX), float(Center.y() * ToY), float(X.x() * ToX), float(X.y() * ToY)},
				                     {float(Y.x() * ToX), float(Y.y() * ToY), float(Wx), float(Wy)},
				                     {Kind, Inner, 0, 0},
				                     {float(E.Color[0] * E.Emission), float(E.Color[1] * E.Emission),
				                      float(E.Color[2] * E.Emission), float(E.Opacity)}});
			}
			End = Begin;
		}
		const int Left = bError ? 0 : std::max(0, qRound((width() - View.width()) * Ratio / 2));
		const int Top = bError ? 0 : std::max(0, qRound((height() - Height) * Ratio / 2));
		const std::array<int, 4> Clip{Left, Top, Pixels.width() - Left, Pixels.height() - Top};
		Report(Renderer->Present(Pixels.width(), Pixels.height(), bRefresh ? Guides.constBits() : nullptr,
		                         std::uint32_t(Guides.bytesPerLine()), Clip, Instances, Batches));
#ifdef GEE_SMOKE
		if (Renderer && property("ReadPreview").toBool())
		{
			QImage Readback(Pixels, QImage::Format_RGBA16FPx4);
			if (!Readback.isNull() && Renderer->ReadFrame(Readback.bits(), Readback.bytesPerLine()))
			{
				setProperty("PreviewImage", Readback.convertToFormat(QImage::Format_RGBA8888));
			}
		}
#endif
	}
#endif

	void FComposition::paintEvent(QPaintEvent*)
	{
#ifdef GEE_GPU_PREVIEW
		if (!Backend.isEmpty())
		{
			PaintGpu();
			return;
		}
#endif
		QPainter Painter(this);
		Painter.fillRect(rect(), QColor("#131416"));
		if (bError)
		{
			Painter.setPen(QColor("#ffb570"));
			Painter.drawText(rect(), Qt::AlignCenter | Qt::TextWordWrap, ErrorText);
			return;
		}
		const double Height = Zoom * std::min(height() - 24., (width() - 24.) / Aspect);
		if (Height <= 0 || !Compiled)
		{
			return;
		}
		Painter.translate(width() * 0.5, height() * 0.5);
		const QRectF View(-Height * Aspect / 2, -Height / 2, Height * Aspect, Height);
		const double Unit = Height * 0.36;
		const FCamera Camera(Yaw, Pitch);
		DrawGuides(Painter, Camera, View, Unit, bGrid, bPerspective);
		// 手前の層から格納した作品を背面から合成する。
		for (auto It = Frame.rbegin(); It != Frame.rend(); ++It)
		{
			const FElement& E = *It;
			const FLayer& Layer = Compiled->Layers()[E.Birth.LayerIndex];
			const FVector Position = bPerspective ? Camera.Rotate(E.Position) : E.Position;
			const double Depth = FCamera::Distance - Position[2];
			if (bPerspective && Depth <= FCamera::Near)
			{
				continue;
			}
			const double Scale = bPerspective ? Unit * FCamera::Distance / Depth : Unit;
			const QPointF Center(Position[0] * Scale, -Position[1] * Scale);
			const auto Channel = [&](double Value)
			{
				return static_cast<float>(std::clamp(Value * E.Emission, 0., 1.));
			};
			QColor Color = QColor::fromRgbF(Channel(E.Color[0]), Channel(E.Color[1]), Channel(E.Color[2]),
			                                 static_cast<float>(E.Opacity));
			Painter.setCompositionMode(Layer.Surface.Blend == Core::EBlendMode::Additive
			                               ? QPainter::CompositionMode_Plus : QPainter::CompositionMode_SourceOver);
			if (const Core::FArcShape* Arc = std::get_if<Core::FArcShape>(&Layer.Shape))
			{
				Painter.save();
				if (bPerspective)
				{
					Painter.setWorldTransform(ProjectPlane(Camera, E, Position, Scale), true);
				}
				const QPointF Origin = bPerspective ? QPointF() : Center;
				const double Radius = bPerspective ? E.RadiusMeters :
				    Unit * E.RadiusMeters * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1]);
				if (Arc->Kind == Core::EArcKind::Ring)
				{
					Painter.setBrush(Qt::NoBrush);
					Painter.setPen(QPen(Color, bPerspective ? E.WidthMeters : std::max(1., E.WidthMeters * Unit)));
				}
				else
				{
					QRadialGradient Glow(Origin, Radius);
					Glow.setColorAt(0, Color);
					Color.setAlpha(0);
					Glow.setColorAt(1, Color);
					Painter.setPen(Qt::NoPen);
					Painter.setBrush(Glow);
				}
				Painter.drawEllipse(Origin, Radius, Radius);
				Painter.restore();
			}
			else if (const Core::FPlaneShape* Plane = std::get_if<Core::FPlaneShape>(&Layer.Shape))
			{
				if (bPerspective && Plane->Facing == Core::EFacing::Fixed)
				{
					Painter.save();
					Painter.setWorldTransform(ProjectPlane(Camera, E, Position, Scale), true);
					Painter.fillRect(QRectF(-0.5, -0.5, 1., 1.), Color);
					Painter.restore();
					continue;
				}
				const double Size = Scale * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1], bPerspective ? E.Basis[0][2] : 0.);
				if (bPerspective && Plane->Facing == Core::EFacing::Camera)
				{
					const double HeightPixels = Scale * E.Scale[1] * std::hypot(E.Basis[1][0], E.Basis[1][1], E.Basis[1][2]);
					Painter.fillRect(QRectF(Center.x() - Size / 2, Center.y() - HeightPixels / 2, Size, HeightPixels), Color);
					continue;
				}
				FVector Velocity = E.Birth.Velocity;
				if (bPerspective)
				{
					Velocity = Camera.Rotate(WorldVector(E, Velocity));
					Velocity[0] += Position[0] * Velocity[2] / Depth;
					Velocity[1] += Position[1] * Velocity[2] / Depth;
				}
				const double Speed = std::hypot(Velocity[0], Velocity[1]);
				const QPointF Axis = Speed > 0 ? QPointF(Velocity[0], -Velocity[1]) / Speed : QPointF(0, -1);
				const QPointF Tail = Center - Axis * Size * Plane->Stretch;
				QColor Halo = Color;
				Halo.setAlphaF(Color.alphaF() * 0.13f);
				Painter.setPen(QPen(Halo, std::max(1., Size * 1.5), Qt::SolidLine, Qt::RoundCap));
				Painter.drawLine(Tail, Center);
				QLinearGradient Trail(Tail, Center);
				Trail.setColorAt(0.76, Color);
				Trail.setColorAt(1, Color.lighter(150));
				Color.setAlpha(0);
				Trail.setColorAt(0, Color);
				Painter.setPen(QPen(QBrush(Trail), std::max(1., Size * 0.46), Qt::SolidLine, Qt::RoundCap));
				Painter.drawLine(Tail, Center);
			}
		}
		if (bPerspective)
		{
			Painter.setClipping(false);
			Camera.DrawAxes(Painter, QPointF(width() * 0.5 - 48, 50 - height() * 0.5));
		}
	}
}
