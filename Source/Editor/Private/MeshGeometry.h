#pragma once
#include "EffectLayer.h"
#include "PreviewRenderer.h"
#include <vector>

class QString;

namespace GEE::Editor
{
	/** 位置とUVを持つ一つの三角形リスト。空なら取込失敗。 */
	using FMeshVertices = std::vector<Rendering::FPreviewVertex>;

	/** 単位直径・単位高さの基本立体を作る。 */
	FMeshVertices BuildSolid(Core::ESolidKind Kind);
	/** 位置・UV付きの単一形状、三角形のみを読み込む。OBJのVを左上原点に直す。 */
	FMeshVertices ReadMesh(const QString& Path);
}
