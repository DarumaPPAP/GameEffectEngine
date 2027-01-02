#include "CurveEditor.h"
#include "Localization.h"
#include "Simulation.h"
#include <QComboBox>
#include <QDialog>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPolygonF>
#include <QSizePolicy>
#include <QKeySequence>
#include <QShortcut>
#include <QSignalBlocker>
#include <QPushButton>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <limits>
#include <variant>
#include <vector>

namespace GEE::Editor
{
	using namespace Core;
	using namespace Editing;

	QRectF FCurveView::Area() const
	{
		return QRectF(rect()).adjusted(64, 12, -16, -24);
	}

	QPointF FCurveView::Position(double Time, double Value) const
	{
		const QRectF R = Area();
		return {R.left() + R.width() * Time / Duration, R.bottom() - R.height() * (Value - Low) / (High - Low)};
	}

	void FCurveView::paintEvent(QPaintEvent*)
	{
		QPainter Painter(this);
		Painter.fillRect(rect(), QColor("#17191e"));
		const QRectF R = Area();
		if (R.isEmpty())
		{
			return;
		}
		for (int I = 0; I <= 4; ++I)
		{
			const double T = I / 4.;
			const QPointF P = Position(T * Duration, std::lerp(Low, High, T));
			Painter.setPen(QColor("#343944"));
			Painter.drawLine(QLineF(R.left(), P.y(), R.right(), P.y()));
			Painter.drawLine(QLineF(P.x(), R.top(), P.x(), R.bottom()));
			Painter.setPen(QColor("#bbc5d4"));
			Painter.drawText(QPointF(4, P.y() + 4), QString::number(std::lerp(Low, High, T), 'g', 4));
			Painter.drawText(QPointF(P.x() - 10, R.bottom() + 17), QString::number(T * Duration * (bLife ? 100. : 1.), 'g', 4));
		}
		if (bHasCursor)
		{
			const QPointF P = Position(Cursor.x(), Cursor.y());
			Painter.setPen(QPen(QColor("#f4aa50"), 1, Qt::DashLine));
			Painter.drawLine(QLineF(P.x(), R.top(), P.x(), R.bottom()));
			Painter.drawLine(QLineF(R.left(), P.y(), R.right(), P.y()));
			Painter.drawEllipse(P, 7., 7.);
		}
		Painter.setRenderHint(QPainter::Antialiasing);
		Painter.setPen(QPen(QColor("#62c6ff"), 2));
		QPolygonF Curve;
		for (int X = 0; X <= R.width(); ++X)
		{
			const double Time = Duration * X / R.width();
			Curve.append(Position(Time, Keys.empty() ? Base : Simulation::Interpolate(Keys, Time)));
		}
		Painter.drawPolyline(Curve);
		Painter.setBrush(QColor("#ffc572"));
		for (const FEffectKey& Key : Keys)
		{
			Painter.drawEllipse(Position(Key.Time, Key.Value), 5., 5.);
		}
	}

	void FCurveView::SetCurve(const FEffectTrack* Track, double BaseValue, double DurationSeconds)
	{
		Base = BaseValue;
		bLife = Track && Track->TimeAxis == ETimeAxis::LifeRatio;
		Duration = bLife ? 1. : DurationSeconds;
		Keys.clear();
		if (Track)
		{
			Keys = Track->Keys;
			std::ranges::sort(Keys, {}, &FEffectKey::Time);
		}
		Low = std::min(0., Base);
		High = std::max(1., Base);
		for (const FEffectKey& Key : Keys)
		{
			Low = std::min(Low, Key.Value);
			High = std::max(High, Key.Value);
			if (Key.Handles)
			{
				for (const std::array<double, 2>& Point : *Key.Handles)
				{
					Low = std::min(Low, Point[1]);
					High = std::max(High, Point[1]);
				}
			}
		}
		bHasCursor = false;
		update();
	}

	void FCurveView::Seek(double Seconds)
	{
		// 粒ごとの寿命比は作品の再生位置に単一の値として対応しない。
		if (!bLife)
		{
			Cursor = QPointF(Seconds, Keys.empty() ? Base : Simulation::Interpolate(Keys, Seconds));
			bHasCursor = true;
			update();
		}
	}

	namespace
	{
		// ドラッグはダイアログ内だけで行い、確定前にセッションの値を変更しない。
		class FPlot final : public FCurveView
		{
		public:
			using FCurveView::Keys;
			using FCurveView::Duration;
			using FCurveView::Cursor;
			using FCurveView::bHasCursor;
			using FCurveView::bLife;
			std::function<void(int)> Select;
			std::function<void(double, double)> Move;

		private:
			bool bDragging = false;

			void mousePressEvent(QMouseEvent* Event) override
			{
				if (Event->button() != Qt::LeftButton)
				{
					return;
				}
				for (std::size_t I = 0; I < Keys.size(); ++I)
				{
					if ((Position(Keys[I].Time, Keys[I].Value) - Event->position()).manhattanLength() < 10)
					{
						Select(static_cast<int>(I));
						bDragging = true;
						return;
					}
				}
				Select(-1);
				const double T = std::clamp((Event->position().x() - Area().left()) / Area().width(), 0., 1.) * Duration;
				Move(T, Keys.empty() ? Base : Simulation::Interpolate(Keys, T));
			}

			void mouseMoveEvent(QMouseEvent* Event) override
			{
				if (bDragging && Event->buttons().testFlag(Qt::LeftButton))
				{
					const QRectF R = Area();
					const double T = std::clamp((Event->position().x() - R.left()) / R.width(), 0., 1.);
					const double V = std::clamp((R.bottom() - Event->position().y()) / R.height(), 0., 1.);
					Move(T * Duration, std::lerp(Low, High, V));
				}
			}

			void mouseReleaseEvent(QMouseEvent*) override
			{
				bDragging = false;
			}
		};
	}

	std::optional<FCommand> EditCurve(QWidget* Parent, const FLocalization& Strings,
	    const FEffectLayer& Layer, const FProperty& Property, const QString& Caption,
	    double TimeSeconds, double DurationSeconds)
	{
		QDialog Dialog(Parent);
		Dialog.setWindowTitle(Strings.Text("Curve") + " · " + Caption);
		QVBoxLayout Layout(&Dialog);
		FPlot Plot;
		Plot.setMinimumSize(490, 210);
		Layout.addWidget(&Plot);
		QFormLayout Form;
		Layout.addLayout(&Form);
		const auto Track = std::ranges::find(Layer.Tracks, Property.Id, &FEffectTrack::PropertyId);
		const bool bExisting = Track != Layer.Tracks.end();
		QComboBox Axis;
		Axis.addItem(Strings.Text("Seconds"));
		Axis.addItem(Strings.Text("Life"));
		if (bExisting)
		{
			Axis.setCurrentIndex(Track->TimeAxis == ETimeAxis::LifeRatio ? 1 : 0);
		}
		Axis.setEnabled(!bExisting && !Property.Id.starts_with("transform."));
		Form.addRow(Strings.Text("Axis"), &Axis);
		QComboBox Selection;
		Selection.addItem(Strings.Text("NewKey"));
		Selection.setObjectName("KeySelection");
		Form.addRow(Strings.Text("Key"), &Selection);
		QDoubleSpinBox Time;
		QDoubleSpinBox Value;
		Time.setObjectName("KeyTime");
		Value.setObjectName("KeyValue");
		Time.setDecimals(9);
		Time.setKeyboardTracking(false);
		Time.setSingleStep(.01);
		Value.setDecimals(9);
		Value.setRange(Property.Minimum.value_or(-std::numeric_limits<double>::max()),
		               Property.Maximum.value_or(std::numeric_limits<double>::max()));
		Value.setSingleStep(.01);
		Form.addRow(Strings.Text("KeyTime"), &Time);
		Form.addRow(Caption, &Value);
		QComboBox Mode;
		Mode.addItems({Strings.Text("Hold"), Strings.Text("Linear"), Strings.Text("Bezier")});
		Mode.setObjectName("Interpolation");
		Form.addRow(Strings.Text("Interpolation"), &Mode);
		std::array<QDoubleSpinBox, 4> Handles;
		QHBoxLayout Points;
		for (std::size_t I = 0; I < Handles.size(); ++I)
		{
			QDoubleSpinBox& Field = Handles[I];
			Field.setDecimals(6);
			Field.setRange(I % 2 ? Value.minimum() : 0., I % 2 ? Value.maximum() : 1.);
			Field.setSingleStep(.05);
			Field.setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
			Points.addWidget(&Field);
		}
		Form.addRow(Strings.Text("Handles"), &Points);
		QHBoxLayout Buttons;
		Layout.addLayout(&Buttons);
		QPushButton Remove(Strings.Text("RemoveKey"));
		QPushButton Cancel(Strings.Text("Cancel"));
		QPushButton Apply(Strings.Text("ApplyKey"));
		Apply.setObjectName("ApplyKey");
		Remove.setObjectName("RemoveKey");
		Buttons.addWidget(&Remove);
		Buttons.addStretch();
		Buttons.addWidget(&Cancel);
		Buttons.addWidget(&Apply);
		Apply.setDefault(true);
		const auto UpdateHandles = [&]()
		{
			Form.setRowVisible(&Points, Mode.currentIndex() == 2);
		};
		QObject::connect(&Mode, &QComboBox::currentIndexChanged, &Dialog, UpdateHandles);
		const double Base = std::get<double>(Property.Value);
		Plot.SetCurve(bExisting ? &*Track : nullptr, Base, DurationSeconds);
		Plot.setFocusPolicy(Qt::StrongFocus);
		QShortcut Delete(QKeySequence::Delete, &Plot);
		Delete.setContext(Qt::WidgetShortcut);
		QObject::connect(&Delete, &QShortcut::activated, &Remove, &QPushButton::click);
		for (const FEffectKey& Key : Plot.Keys)
		{
			Selection.addItem(QString::number(Key.Time * (Axis.currentIndex() ? 100. : 1.), 'g', 10) +
			                  (Axis.currentIndex() ? " %" : " s"));
		}
		const auto ShowCursor = [&]()
		{
			Plot.Cursor = QPointF(Time.value() / (Plot.bLife ? 100. : 1.), Value.value());
			Plot.bHasCursor = true;
			Plot.update();
		};
		QObject::connect(&Time, &QDoubleSpinBox::valueChanged, &Dialog, ShowCursor);
		QObject::connect(&Value, &QDoubleSpinBox::valueChanged, &Dialog, ShowCursor);
		// 未編集の欄は表示桁数に丸めず、元のキーから引き継ぐ。
		const FEffectKey* Original = nullptr;
		double DisplayTime = 0.;
		double DisplayValue = 0.;
		std::array<double, 4> DisplayHandles{};
		const auto AtTime = [&](double T) -> const FEffectKey*
		{
			for (const FEffectKey& Other : Plot.Keys)
			{
				if (std::round(Other.Time * 1e9) == std::round(T * 1e9))
				{
					return &Other;
				}
			}
			return nullptr;
		};
		const auto LoadFields = [&](const FEffectKey* Key, double T)
		{
			Original = Key;
			DisplayTime = Time.value();
			Value.setValue(Key ? Key->Value : Plot.Keys.empty() ? Base : Simulation::Interpolate(Plot.Keys, T));
			DisplayValue = Value.value();
			Mode.setCurrentIndex(Key ? static_cast<int>(Key->Interpolation) : 1);
			for (std::size_t I = 0; I < Handles.size(); ++I)
			{
				Handles[I].setValue(Key && Key->Handles ? (*Key->Handles)[I / 2][I % 2]
				    : I % 2 ? Value.value() : I == 0 ? .33 : .67);
				DisplayHandles[I] = Handles[I].value();
			}
			UpdateHandles();
			ShowCursor();
		};
		const auto Load = [&]()
		{
			const bool bLife = Axis.currentIndex() == 1;
			Plot.bLife = bLife;
			Plot.Duration = bLife ? 1. : DurationSeconds;
			const QSignalBlocker Block(Time);
			Time.setMaximum(bLife ? 100. : DurationSeconds);
			Time.setSuffix(bLife ? " %" : " s");
			const int Index = Selection.currentIndex() - 1;
			const double T = Index < 0 ? (bLife ? 0. : TimeSeconds) : Plot.Keys[static_cast<std::size_t>(Index)].Time;
			Time.setValue(T * (bLife ? 100. : 1.));
			LoadFields(Index < 0 ? AtTime(T) : &Plot.Keys[static_cast<std::size_t>(Index)], T);
			Remove.setEnabled(Index >= 0);
		};
		QObject::connect(&Time, &QDoubleSpinBox::valueChanged, &Dialog, [&](double Input)
		{
			if (Selection.currentIndex() == 0)
			{
				const double T = Input / (Plot.bLife ? 100. : 1.);
				const FEffectKey* Target = AtTime(T);
				if (Target && Target != Original)
				{
					const double Entered = Value.value();
					const bool bEdited = Entered != DisplayValue;
					LoadFields(Target, T);
					if (bEdited)
					{
						Value.setValue(Entered);
					}
				}
				else if (!Target && Value.value() == DisplayValue && !Plot.Keys.empty())
				{
					// 時刻だけを変更した新規キーは、移動先での評価値を初期値にする。
					Value.setValue(Simulation::Interpolate(Plot.Keys, T));
					DisplayValue = Value.value();
				}
				Original = Target;
			}
		});
		QObject::connect(&Axis, &QComboBox::currentIndexChanged, &Dialog, Load);
		QObject::connect(&Selection, &QComboBox::currentIndexChanged, &Dialog, Load);
		Plot.Select = [&](int Index) { Selection.setCurrentIndex(Index + 1); };
		Plot.Move = [&](double T, double V)
		{
			Time.setValue(T * (Axis.currentIndex() ? 100. : 1.));
			Value.setValue(V);
		};
		Load();
		std::optional<FCommand> Result;
		QObject::connect(&Cancel, &QPushButton::clicked, &Dialog, &QDialog::reject);
		QObject::connect(&Remove, &QPushButton::clicked, &Dialog, [&]()
		{
			const FEffectKey& Key = Plot.Keys.at(static_cast<std::size_t>(Selection.currentIndex() - 1));
			Result = FRemoveKey{Layer.LayerId, Property.Id, Key.KeyId};
			Dialog.accept();
		});
		QObject::connect(&Apply, &QPushButton::clicked, &Dialog, [&]()
		{
			const bool bLife = Axis.currentIndex() == 1;
			FEffectKey Key;
			Key.Time = Original && Time.value() == DisplayTime ? Original->Time : Time.value() / (bLife ? 100. : 1.);
			Key.Value = Original && Value.value() == DisplayValue ? Original->Value : Value.value();
			Key.Interpolation = static_cast<EInterpolationMode>(Mode.currentIndex());
			if (Key.Interpolation == EInterpolationMode::Bezier)
			{
				Key.Handles.emplace();
				for (std::size_t I = 0; I < Handles.size(); ++I)
				{
					(*Key.Handles)[I / 2][I % 2] = Original && Original->Handles && Handles[I].value() == DisplayHandles[I]
					    ? (*Original->Handles)[I / 2][I % 2] : Handles[I].value();
				}
			}
			if (Original)
			{
				Key.KeyId = Original->KeyId;
				if (Key == *Original)
				{
					Dialog.accept();
					return;
				}
			}
			else
			{
				Key.KeyId.Value = "new";
				while (std::ranges::contains(Plot.Keys, Key.KeyId, &FEffectKey::KeyId))
				{
					Key.KeyId.Value += "x";
				}
			}
			Result = FPutKey{Layer.LayerId, Property.Id, std::string(Property.Unit),
			                 bLife ? ETimeAxis::LifeRatio : ETimeAxis::Seconds, Key};
			Dialog.accept();
		});
		Dialog.exec();
		return Result;
	}
}
