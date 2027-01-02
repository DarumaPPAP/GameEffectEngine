#pragma once
#include "Edit.h"
#include <QString>
#include <QWidget>
#include <optional>
#include <vector>

namespace GEE::Editor
{
	class FLocalization;

	/** 編集ダイアログと下部パネルが共有するカーブ表示。 */
	class FCurveView : public QWidget
	{
	public:
		/** キーはコピーを保持する。トラックがなければ基準値を表示する。 */
		void SetCurve(const Core::FEffectTrack* Track, double BaseValue, double DurationSeconds);
		/** 作品時刻のキーに対して再生位置と評価値を表示する。 */
		void Seek(double Seconds);

	protected:
		void paintEvent(QPaintEvent*) override;
		QRectF Area() const;
		QPointF Position(double Time, double Value) const;

		std::vector<Core::FEffectKey> Keys;
		double Base = 0;
		double Duration = 1;
		QPointF Cursor;
		bool bHasCursor = false;
		bool bLife = false;
		double Low = 0;
		double High = 1;
	};

	/** 選択した基準値とキーを表示し、確定した一操作だけを呼出側へ返す。 */
	std::optional<Editing::FCommand> EditCurve(QWidget* Parent, const FLocalization& Strings,
	    const Core::FEffectLayer& Layer, const Editing::FProperty& Property, const QString& Caption,
	    double TimeSeconds, double DurationSeconds);
}
