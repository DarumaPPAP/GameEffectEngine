#pragma once
#include <QMouseEvent>
#include <QPainter>
#include <QPolygon>
#include <QSlider>
#include <algorithm>

namespace GEE::Editor
{
	/** タイムラインと同じ幅で作品秒を表示し、既存のシーク処理へ渡す。 */
	class FTimeRuler final : public QSlider
	{
	public:
		/** 作品の長さは秒単位。 */
		double Duration = 1;

		FTimeRuler() : QSlider(Qt::Horizontal)
		{
			setFixedHeight(34);
			setCursor(Qt::PointingHandCursor);
		}

	protected:
		void paintEvent(QPaintEvent*) override
		{
			QPainter Painter(this);
			Painter.fillRect(rect(), QColor("#292c32"));
			const int Width = width() - 1;
			for (int I = 0; I <= 50; ++I)
			{
				const int X = Width * I / 50;
				Painter.fillRect(X, I % 5 ? 30 : 24, 1, 10, QColor("#727884"));
				if (I % (Width < 700 ? 10 : 5) == 0 && I < 50)
				{
					Painter.setPen(QColor("#bbc0ca"));
					Painter.drawText(X + 4, 16, QString::number(Duration * I / 50., 'g', 4) + "s");
				}
			}
			const int X = qRound(static_cast<double>(value()) * Width / maximum());
			Painter.setPen(Qt::NoPen);
			Painter.setBrush(QColor("#5fc0ff"));
			Painter.drawPolygon(QPolygon{QPoint(X - 6, 18), QPoint(X + 6, 18), QPoint(X + 6, 27),
			    QPoint(X, 34), QPoint(X - 6, 27)});
		}

		void mousePressEvent(QMouseEvent* Event) override
		{
			if (Event->button() == Qt::LeftButton)
			{
				setSliderDown(true);
				mouseMoveEvent(Event);
			}
		}

		void mouseMoveEvent(QMouseEvent* Event) override
		{
			if (isSliderDown())
			{
				setValue(qRound(std::clamp(Event->position().x() / std::max(1, width() - 1), 0., 1.) * maximum()));
			}
		}

		void mouseReleaseEvent(QMouseEvent* Event) override
		{
			if (Event->button() == Qt::LeftButton)
			{
				setSliderDown(false);
			}
		}
	};
}
