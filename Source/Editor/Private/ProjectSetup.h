#pragma once
#include "EffectDocument.h"
#include <array>
#include <optional>

class QWidget;

namespace GEE::Editor
{
	class FLocalization;

	/** 設定を確認したときだけ空の作品を返す。現在の作品を変更しない。 */
	std::optional<Core::FEffectDocument> CreateProject(QWidget* Parent, const FLocalization& Strings);

	/** 同梱の作例や利用者のファイルを開かずに追加できる層の原型。 */
	std::array<Core::FEffectLayer, 8> BuiltInPresets();
}
