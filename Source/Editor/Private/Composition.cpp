#include "Composition.h"
#include <QPainter>
#include <QRadialGradient>
#include <algorithm>
#include <cmath>
#include <expected>
#include <utility>
#include <variant>

namespace GEE::Editor
{
	using namespace Simulation;

	void FComposition::SetDocument(const Core::FEffectDocument& Document)
	{
		Aspect = static_cast<double>(Document.Resolution[0]) / Document.Resolution[1];
		Frame.clear();
		Compiled.reset();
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
		update();
	}

	void FComposition::SetErrorText(const QString& Text)
	{
		ErrorText = Text;
		update();
	}

	void FComposition::SetZoom(double Scale)
	{
		Zoom = Scale;
		update();
	}

	void FComposition::SetGrid(bool bEnabled)
	{
		bGrid = bEnabled;
		update();
	}

	void FComposition::paintEvent(QPaintEvent*)
	{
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
		Painter.setClipRect(View);
		Painter.fillRect(View, QColor("#090b11"));
		const double Unit = Height * 0.36;
		if (bGrid)
		{
			Painter.setPen(QColor("#191d26"));
			for (int I = -12; I <= 12; ++I)
			{
				const double P = I * Unit / 4;
				Painter.drawLine(QLineF(P, View.top(), P, View.bottom()));
				Painter.drawLine(QLineF(View.left(), P, View.right(), P));
			}
		}
		Painter.setRenderHint(QPainter::Antialiasing);
		// 最前面の層が先頭。先行版では平面と円形の見た目を2Dで近似する。
		for (auto It = Frame.rbegin(); It != Frame.rend(); ++It)
		{
			const FElement& E = *It;
			const FLayer& Layer = Compiled->Layers()[E.Birth.LayerIndex];
			const QPointF Center(E.Position[0] * Unit, -E.Position[1] * Unit);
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
				const double Radius = Unit * E.RadiusMeters * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1]);
				if (Arc->Kind == Core::EArcKind::Ring)
				{
					Painter.setBrush(Qt::NoBrush);
					Painter.setPen(QPen(Color, std::max(1., E.WidthMeters * Unit)));
				}
				else
				{
					QRadialGradient Glow(Center, Radius);
					Glow.setColorAt(0, Color);
					Color.setAlpha(0);
					Glow.setColorAt(1, Color);
					Painter.setPen(Qt::NoPen);
					Painter.setBrush(Glow);
				}
				Painter.drawEllipse(Center, Radius, Radius);
			}
			else if (const Core::FPlaneShape* Plane = std::get_if<Core::FPlaneShape>(&Layer.Shape))
			{
				const double Size = Unit * E.Scale[0] * std::hypot(E.Basis[0][0], E.Basis[0][1]);
				const FVector& Velocity = E.Birth.Velocity;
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
	}
}
