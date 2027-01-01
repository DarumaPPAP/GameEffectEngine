#pragma once
#include "EffectDocument.h"
#include <array>
#include <optional>
#include <vector>

class QWidget;

namespace GEE::Editor
{
	class FLocalization;

	/** 設定を確認したときだけ空の作品を返す。現在の作品を変更しない。 */
	std::optional<Core::FEffectDocument> CreateProject(QWidget* Parent, const FLocalization& Strings);

	/** 同梱の作例や利用者のファイルを開かずに追加できる層の原型。 */
	std::array<Core::FEffectLayer, 11> BuiltInPresets();

	/** 作例03〜06。参照を持つ層は一括で追加する。 */
	enum class ESpatialPreset
	{
		Slash,
		Projectile,
		Beam,
		Aura
	};

	/** 作品の終端を超えないよう、作例内の作品秒キーを調整する。 */
	std::vector<Core::FEffectLayer> SpatialPreset(ESpatialPreset Kind, double DurationSeconds);
}
