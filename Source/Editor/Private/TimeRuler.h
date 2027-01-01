#pragma once
#include <QMouseEvent>
#include <QPainter>
#include <QPolygon>
#include <QSlider>
#include <algorithm>
#include <functional>

namespace GEE::Editor
{
	/** タイムラインと同じ幅で作品秒を表示し、既存のシーク処理へ渡す。 */
	class FTimeRuler final : public QSlider
	{
	public:
		/** 作品の長さは秒単位。 */
		double Duration = 1;
		double Progress = 0;
		double Begin = 0;
		double Span = 1;
		/** 作品の先頭からの秒数を編集画面に渡す。 */
		std::function<void(double)> Scrub;

		/** 作品全体に対する比率を現在の表示範囲の座標へ変換する。 */
		double Display(double Ratio) const
		{
			return (Ratio - Begin) / Span;
		}

		/** 目盛りとバーで同じ表示範囲を使い、ポインターの下の時刻を保つ。 */
		void ZoomAt(double X, int Delta)
		{
			const double Anchor = std::clamp(X / std::max(1, width() - 1), 0., 1.);
			const double Next = std::clamp(Span * (Delta > 0 ? .5 : 2.), 1. / 1024., 1.);
			Begin = std::clamp(Begin + Anchor * (Span - Next), 0., 1. - Next);
			Span = Next;
			update();
		}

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
					Painter.drawText(X + 4, 16, QString::number(Duration * (Begin + Span * I / 50.), 'g', 7) + "s");
				}
			}
			const int X = qRound(Display(Progress) * Width);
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
				const double Ratio = std::clamp(Event->position().x() / std::max(1, width() - 1), 0., 1.);
				Scrub(Duration * (Begin + Span * Ratio));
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
