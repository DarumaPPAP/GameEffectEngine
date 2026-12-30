#pragma once
#include "EditSession.h"
#include <QString>
#include <optional>

class QWidget;

namespace GEE::Editor
{
	class FLocalization;

	/** 選択した基準値とキーを表示し、確定した一操作だけを呼出側へ返す。 */
	std::optional<Editing::FCommand> EditCurve(QWidget* Parent, const FLocalization& Strings,
	    const Core::FEffectLayer& Layer, const Editing::FProperty& Property, const QString& Caption,
	    double TimeSeconds, double DurationSeconds);
}
