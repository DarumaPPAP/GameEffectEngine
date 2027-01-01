#include "Composition.h"
#include "DocumentValidation.h"
#include <QPainter>
#include <QLineF>
#include <QMouseEvent>
#include <QTransform>
#include <numbers>
#include <algorithm>
#include <cmath>
#include <expected>
#include <utility>
#include <variant>
#include <QCoreApplication>
#include <QFile>
#include <QVariant>
#include <QPlatformSurfaceEvent>
#include <numeric>
#include <limits>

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

		std::array<FVector, 3> ViewAxes(const FCamera& Camera, const FElement& E)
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
			const FVector Z = Camera.Rotate(WorldVector(E, {Cz * Sy * Cx + Sz * Sx, Sz * Sy * Cx - Cz * Sx, Cy * Cx}));
			return {X, Y, Z};
		}

		QTransform ProjectPlane(const FCamera& Camera, const FElement& E, const FVector& Position, double Scale, bool bPerspective)
		{
			const std::array<FVector, 3> Axes = ViewAxes(Camera, E);
			const FVector& X = Axes[0];
			const FVector& Y = Axes[1];
			const double Depth = bPerspective ? FCamera::Distance - Position[2] : std::numeric_limits<double>::infinity();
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
		Guides = {};
		update();
	}

	void FComposition::ResetCamera()
	{
		Yaw = InitialYaw;
		Pan = {};
		Guides = {};
		Pitch = InitialPitch;
		update();
	}

	void FComposition::mousePressEvent(QMouseEvent* Event)
	{
		Previous = Event->position();
	}

	void FComposition::mouseMoveEvent(QMouseEvent* Event)
	{
		if (Event->buttons().testFlag(Qt::MiddleButton))
		{
			Pan += Event->position() - Previous;
			Previous = Event->position();
			Guides = {};
			update();
		}
		else if (bPerspective && Event->buttons().testFlag(Qt::LeftButton))
		{
			const QPointF Delta = Event->position() - Previous;
			Previous = Event->position();
			constexpr double RadiansPerPixel = 0.008;
			Yaw -= Delta.x() * RadiansPerPixel;
			Guides = {};
			Pitch = std::clamp(Pitch + Delta.y() * RadiansPerPixel, -1.52, 1.52);
			update();
		}
	}

	void FComposition::mouseDoubleClickEvent(QMouseEvent* Event)
	{
		Previous = Event->position();
		if (Event->button() == Qt::LeftButton)
		{
			ResetCamera();
		}
	}

	void FComposition::ClearAssets()
	{
		Meshes.clear();
		SolidIndices.fill(0);
		MeshIndices.clear();
		UploadedMeshes = 0;
		Images.clear();
		ImageIndices.clear();
		Uploaded = 0;
		if (Renderer)
		{
			Renderer->ClearAssets();
		}
	}

	void FComposition::AddMesh(const Core::FAssetId& Id, FMeshVertices Vertices)
	{
		Meshes.push_back(std::move(Vertices));
		MeshIndices.emplace(Id.Value, Meshes.size());
	}

	bool FComposition::CanDivide(const Core::FAssetId& Id, const Core::FSpriteSheet& Sheet) const
	{
		const auto Found = ImageIndices.find(Id.Value);
		if (Found == ImageIndices.end())
		{
			return false;
		}
		const QImage& Image = Images[Found->second - 1];
		return Sheet.CanDivide(std::uint32_t(Image.width()), std::uint32_t(Image.height()));
	}

	void FComposition::AddImage(const Core::FAssetId& Id, const QImage& Image)
	{
		Images.push_back(Image.convertToFormat(QImage::Format_RGBA8888));
		ImageIndices.emplace(Id.Value, Images.size());
	}

	void FComposition::SetDocument(const Core::FEffectDocument& Document)
	{
		for (const Core::FEffectLayer& Layer : Document.Layers)
		{
			if (const Core::FSolidShape* Solid = std::get_if<Core::FSolidShape>(&Layer.Shape))
			{
				std::size_t& Index = SolidIndices[static_cast<std::size_t>(Solid->Kind)];
				if (!Index)
				{
					Meshes.push_back(BuildSolid(Solid->Kind));
					Index = Meshes.size();
				}
			}
		}
		Aspect = static_cast<double>(Document.Resolution[0]) / Document.Resolution[1];
		Frame.clear();
		Compiled.reset();
		Guides = {};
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
		const bool bPreviousError = bError;
		if (Compiled)
		{
			// Editorの時刻評価に割り当てる候補数。作品の保存上限にはしない。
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
		if (bPreviousError != bError)
		{
			Guides = {};
		}
		update();
	}

	void FComposition::SetErrorText(const QString& Text)
	{
		ErrorText = Text;
		Guides = {};
		update();
	}

	void FComposition::SetZoom(double Scale)
	{
		Zoom = Scale;
		Guides = {};
		update();
	}

	void FComposition::SetGrid(bool bEnabled)
	{
		bGrid = bEnabled;
		Guides = {};
		update();
	}

	void FComposition::SetBackend(const QString& Name)
	{
		Backend = Name;
		setAttribute(Qt::WA_NativeWindow);
		setAttribute(Qt::WA_PaintOnScreen);
		setAttribute(Qt::WA_NoSystemBackground);
		setAttribute(Qt::WA_OpaquePaintEvent);
	}

	QPaintEngine* FComposition::paintEngine() const
	{
		return nullptr;
	}

	bool FComposition::event(QEvent* Event)
	{
		if (Event->type() == QEvent::DevicePixelRatioChange)
		{
			Guides = {};
			update();
		}
		if (Renderer && (Event->type() == QEvent::WinIdChange ||
		    (Event->type() == QEvent::PlatformSurface &&
		     static_cast<QPlatformSurfaceEvent*>(Event)->surfaceEventType() == QPlatformSurfaceEvent::SurfaceAboutToBeDestroyed)))
		{
			Renderer.reset();
			Guides = {};
		}
		return QWidget::event(Event);
	}

	void FComposition::paintEvent(QPaintEvent*)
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
			Uploaded = 0;
			UploadedMeshes = 0;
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
		while (UploadedMeshes < Meshes.size())
		{
			if (!Renderer->AddMesh(Meshes[UploadedMeshes]))
			{
				Report(EPreviewResult::Resource);
				return;
			}
			++UploadedMeshes;
		}
		while (Uploaded < Images.size())
		{
			const QImage& Image = Images[Uploaded];
			if (!Renderer->AddImage(Image.constBits(), Image.width(), Image.height(), Image.bytesPerLine()))
			{
				Report(EPreviewResult::Resource);
				return;
			}
			++Uploaded;
		}
		const double Height = Zoom * std::min(height() - 24., (width() - 24.) / Aspect);
		const double Unit = Height * .36;
		const FCamera Camera(bPerspective ? Yaw : 0., bPerspective ? Pitch : 0.);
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
				Painter.translate(Pan);
				DrawGuides(Painter, Camera, View.translated(-Pan), Unit, bGrid, bPerspective);
				Painter.translate(-Pan);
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
			const FVector& Point = E.RibbonPoints.empty() ? E.Position : E.RibbonPoints[E.RibbonPoints.size() / 2];
			return bPerspective ? Camera.Rotate(Point) : Point;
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
			const FLayer& Layer = Compiled->Layers()[Index];
			const bool bAdditive = Layer.Surface.Blend == Core::EBlendMode::Additive;
			const Core::FEffectSurface& Surface = Layer.Surface;
			const auto ImageIndexOf = [&](const std::optional<Core::FAssetId>& Id) -> std::size_t
			{
				if (!Id)
				{
					return 0;
				}
				const auto Found = ImageIndices.find(Id->Value);
				return Found == ImageIndices.end() ? Images.size() + 1 : Found->second;
			};
			const std::size_t ImageIndex = ImageIndexOf(Surface.ImageId);
			const std::size_t MaskIndex = ImageIndexOf(Surface.MaskId);
			const std::size_t NoiseIndex = Surface.Dissolve ? ImageIndexOf(Surface.Dissolve->NoiseId) : 0;
			std::size_t MeshIndex = 0;
			if (const Core::FSolidShape* Solid = std::get_if<Core::FSolidShape>(&Layer.Shape))
			{
				MeshIndex = SolidIndices[static_cast<std::size_t>(Solid->Kind)];
			}
			else if (const Core::FMeshShape* Mesh = std::get_if<Core::FMeshShape>(&Layer.Shape))
			{
				const auto Found = MeshIndices.find(Mesh->AssetId.Value);
				MeshIndex = Found == MeshIndices.end() ? Meshes.size() + 1 : Found->second;
			}
			if (ImageIndex > Images.size() || MaskIndex > Images.size() || NoiseIndex > Images.size() ||
			    MeshIndex > Meshes.size() ||
			    (Surface.Sheet && !CanDivide(*Surface.ImageId, *Surface.Sheet)))
			{
				End = Begin;
				continue;
			}
			for (const std::size_t I : Order)
			{
				const FElement& E = Frame[I];
				const auto AppendInstance = [&](Rendering::FPreviewInstance Instance)
				{
					// 展開後の描画単位を全形状で数え、超過したフレームは提示しない。
					if (Instances.size() >= PreviewCapacity)
					{
						bError = true;
						Guides = {};
						update();
						return false;
					}
					if (Batches.empty() || Batches.back().bAdditive != bAdditive || Batches.back().ImageIndex != ImageIndex ||
					    Batches.back().MeshIndex != MeshIndex || Batches.back().MaskIndex != MaskIndex || Batches.back().NoiseIndex != NoiseIndex)
					{
						Batches.push_back({std::uint32_t(Instances.size()), 0, bAdditive, ImageIndex, MaskIndex, NoiseIndex, MeshIndex});
					}
					const double Angle = std::fmod(E.AgeSeconds * Surface.UVSpin, 360.) * std::numbers::pi / 180.;
					Instance.UV = {float(std::fmod(E.AgeSeconds * Surface.UVSpeed[0], 1.)),
					               float(std::fmod(E.AgeSeconds * Surface.UVSpeed[1], 1.)), float(std::cos(Angle)), float(std::sin(Angle))};
					if (Surface.Sheet)
					{
						const Core::FSpriteSheet& Sheet = *Surface.Sheet;
						// 秒の丸めで整数境界の直前に戻らないよう、評価時の刻みに戻してから速度を掛ける。
						const double AgeTicks = std::round(E.AgeSeconds * Core::TicksPerSecond);
						const double FrameNumber = std::floor(AgeTicks * Sheet.FramesPerSecond / Core::TicksPerSecond);
						const double Offset = Sheet.bLoop ? std::fmod(FrameNumber, Sheet.FrameCount) :
						                      std::min(FrameNumber, double(Sheet.FrameCount - 1));
						const std::uint64_t Cell = Sheet.StartFrameIndex + (std::isfinite(Offset) ? std::uint64_t(Offset) : 0);
						Instance.Cell = {float(Cell % Sheet.Columns), float(Cell / Sheet.Columns), float(Sheet.Columns), float(Sheet.Rows)};
					}
					if (Surface.Dissolve)
					{
						const FVector& Edge = Surface.Dissolve->EdgeColor;
						Instance.Edge = {float(Edge[0] * E.Emission), float(Edge[1] * E.Emission), float(Edge[2] * E.Emission), 0};
						Instance.Dissolve = {float(E.DissolveThreshold), float(Surface.Dissolve->Edge), 0, 0};
					}
					++Batches.back().Count;
					Instances.push_back(Instance);
					return true;
				};
				const std::array<float, 4> Color{float(E.Color[0] * E.Emission), float(E.Color[1] * E.Emission),
				                                 float(E.Color[2] * E.Emission), float(E.Opacity)};
				if (const Core::FRibbonShape* Ribbon = std::get_if<Core::FRibbonShape>(&Layer.Shape))
				{
					const std::vector<FVector>& Points = E.RibbonPoints;
					const auto Length = [&](std::size_t J)
					{
						const FVector& A = Points[J - 1];
						const FVector& B = Points[J];
						return std::hypot(B[0] - A[0], B[1] - A[1], B[2] - A[2]);
					};
					double Total = 0;
					for (std::size_t J = 1; J < Points.size(); ++J)
					{
						Total += Length(J);
					}
					if (Total == 0)
					{
						continue;
					}
					const auto ViewPoint = [&](std::size_t J)
					{
						return bPerspective ? Camera.Rotate(Points[J]) : Points[J];
					};
					const bool bHistory = std::holds_alternative<Core::FRibbonHistory>(Ribbon->Source);
					double Along = 0;
					QPointF Side(1, 0);
					std::array<float, 4> PreviousSection{};
					float PreviousW = 0;
					float PreviousU = 0;
					float PreviousFade = 0;
					for (std::size_t J = 0; J < Points.size(); ++J)
					{
						const FVector A = ViewPoint(J ? J - 1 : J);
						const FVector P = ViewPoint(J);
						const FVector B = ViewPoint(std::min(J + 1, Points.size() - 1));
						const double W = bPerspective ? 1 - P[2] / FCamera::Distance : 1;
						const double Dz = bPerspective ? (B[2] - A[2]) / FCamera::Distance : 0;
						const QPointF Tangent((B[0] - A[0]) * W + P[0] * Dz, (A[1] - B[1]) * W - P[1] * Dz);
						const double Norm = std::hypot(Tangent.x(), Tangent.y());
						if (Norm > 0)
						{
							Side = QPointF(-Tangent.y(), Tangent.x()) / Norm;
						}
						const QPointF Center = QPointF(P[0], -P[1]) * Unit + Pan * W;
						const QPointF Half = Side * (E.WidthMeters * .5 * Unit);
						const std::array<float, 4> Section{float(Center.x() * ToX), float(Center.y() * ToY),
						                                   float(Half.x() * ToX), float(Half.y() * ToY)};
						const double Span = J ? Length(J) : 0;
						Along += Span;
						const double LengthRatio = Along / Total;
						const float U = float(Ribbon->UV == Core::ERibbonUV::Repeat ? Along : LengthRatio);
						const float Fade = Ribbon->Fade > 0 ? float((bHistory ? LengthRatio : 1 - LengthRatio) / Ribbon->Fade) : 1;
						if (Span > 0 && PreviousW > FCamera::Near / FCamera::Distance && W > FCamera::Near / FCamera::Distance)
						{
							if (!AppendInstance({PreviousSection, Section, {-2, 0, PreviousW, float(W)}, Color,
							                     {PreviousU, U, PreviousFade, Fade}}))
							{
								return;
							}
						}
						PreviousSection = Section;
						PreviousW = float(W);
						PreviousU = U;
						PreviousFade = Fade;
					}
					continue;
				}
				const FVector Position = Project(E);
				if (MeshIndex)
				{
					const std::array<FVector, 3> Axes = ViewAxes(Camera, E);
					FPreviewInstance Instance{};
					Instance.Color = Color;
					for (std::size_t J = 0; J < 4; ++J)
					{
						const FVector& Axis = J < 3 ? Axes[J] : Position;
						const double Size = J < 3 ? E.Scale[J] : 1.;
						const double W = (J == 3 ? 1. : 0.) - (bPerspective ? Axis[2] * Size / FCamera::Distance : 0.);
						Instance.CenterAndX[J] = float((Axis[0] * Size * Unit + Pan.x() * W) * ToX);
						Instance.YAndDepth[J] = float((-Axis[1] * Size * Unit + Pan.y() * W) * ToY);
						Instance.Shape[J] = float(W);
					}
					if (!AppendInstance(Instance))
					{
						return;
					}
					continue;
				}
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
				std::array<float, 4> Shape{};
				const auto Append = [&]()
				{
					// 平行移動は透視除算後の画面座標に適用する。
					const QPointF Origin = Center + Pan;
					const QPointF U = X + Pan * Wx;
					const QPointF V = Y + Pan * Wy;
					return AppendInstance({{float(Origin.x() * ToX), float(Origin.y() * ToY), float(U.x() * ToX), float(U.y() * ToY)},
					                     {float(V.x() * ToX), float(V.y() * ToY), float(Wx), float(Wy)}, Shape,
					                     Color});
				};
				const auto Fixed = [&](double Radius)
				{
					const QTransform M = ProjectPlane(Camera, E, Position, Scale, bPerspective);
					X = QPointF(M.m11(), M.m12()) * Radius;
					Y = QPointF(M.m21(), M.m22()) * Radius;
					Wx = M.m13() * Radius;
					Wy = M.m23() * Radius;
				};
				const double Size = Scale * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1],
				                                                       E.Basis[0][2]);
				if (const Core::FArcShape* Arc = std::get_if<Core::FArcShape>(&Layer.Shape))
				{
					const double Turns = E.AngleDegrees / 360.;
					const double Inner = Arc->Kind == Core::EArcKind::Ring
					    ? std::max(0., 1. - E.WidthMeters / E.RadiusMeters)
					    : Arc->Kind == Core::EArcKind::Circle ? -1. : -2.;
					Shape = {float(Arc->Copies), float(Inner), float(Turns * E.Trim[0]),
					         float(Turns * (E.Trim[1] - E.Trim[0]))};
					Fixed(E.RadiusMeters);
				}
				else if (const Core::FLineShape* Line = std::get_if<Core::FLineShape>(&Layer.Shape))
				{
					// 局所 XY 面で累積距離を切ってから、幅を持つ各区間を平面へ投影する。
					const QTransform M = ProjectPlane(Camera, E, Position, Scale, bPerspective);
					const auto Point = [&](std::size_t J)
					{
						return QPointF(Line->Points[J][0], Line->Points[J][1]);
					};
					double Total = 0;
					for (std::size_t J = 1; J < Line->Points.size(); ++J)
					{
						Total += QLineF(Point(J - 1), Point(J)).length();
					}
					double Distance = 0;
					for (std::size_t J = 1; J < Line->Points.size(); ++J)
					{
						const QPointF Start = Point(J - 1);
						const QLineF Segment(Start, Point(J));
						const double Length = Segment.length();
						const double From = std::max(0., Total * E.Trim[0] - Distance);
						const double To = std::min(Length, Total * E.Trim[1] - Distance);
						Distance += Length;
						if (From >= To)
						{
							continue;
						}
						const QPointF Direction = (Point(J) - Start) / Length;
						const QPointF Mid = Start + Direction * ((From + To) * .5);
						for (std::uint32_t Copy = 0; Copy < Line->Copies; ++Copy)
						{
							QTransform Local = M;
							Local.rotate(360. * Copy / Line->Copies);
							Local.translate(Mid.x(), Mid.y());
							Local.rotateRadians(std::atan2(Direction.y(), Direction.x()));
							if (Local.m33() <= 0)
							{
								continue;
							}
							const double HalfLength = (To - From) * .5 / Local.m33();
							const double HalfWidth = E.WidthMeters * .5 / Local.m33();
							Center = QPointF(Local.m31(), Local.m32()) / Local.m33();
							X = QPointF(Local.m11(), Local.m12()) * HalfLength;
							Y = QPointF(Local.m21(), Local.m22()) * HalfWidth;
							Wx = Local.m13() * HalfLength;
							Wy = Local.m23() * HalfWidth;
							if (!Append())
							{
								return;
							}
						}
					}
					continue;
				}
				else if (const Core::FPlaneShape* Plane = std::get_if<Core::FPlaneShape>(&Layer.Shape))
				{
					if (Plane->Facing == Core::EFacing::Fixed)
					{
						Fixed(.5);
					}
					else if (Plane->Facing == Core::EFacing::Camera)
					{
						X.setX(Size * .5);
						Y.setY(-Scale * E.Scale[1] * std::hypot(E.Basis[1][0], E.Basis[1][1], E.Basis[1][2]) * .5);
					}
					else
					{
						Shape[0] = -1;
						FVector V = WorldVector(E, E.Birth.Velocity);
						if (bPerspective)
						{
							V = Camera.Rotate(V);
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
				if (!Append())
				{
					return;
				}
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
}
