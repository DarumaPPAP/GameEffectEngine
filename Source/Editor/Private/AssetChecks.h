#pragma once
#include "Composition.h"
#include "EditSession.h"
#include "MeshGeometry.h"
#include <QImage>
#include <QImageReader>
#include <QSize>
#include <QString>
#include <algorithm>
#include <cstdint>
#include <expected>
#include <vector>

namespace GEE::Editor
{
	/** 割当時は PNG と OBJ の読込、シート編集時は表示中と再読込後の両方の寸法を検査する。描画中には呼ばない。 */
	inline bool CanUseAsset(const Application::FEditSession& Session, const FComposition& Canvas,
	                        const Core::FAssetId& Id, const Core::FSpriteSheet* Sheet = nullptr)
	{
		if (!Canvas.HasAsset(Id) || (Sheet && !Canvas.CanDivide(Id, *Sheet)))
		{
			return false;
		}
		const std::vector<Core::FEffectAsset>& Assets = Session.Document().Assets;
		const auto Asset = std::ranges::find(Assets, Id, &Core::FEffectAsset::AssetId);
		if (Asset == Assets.end())
		{
			return false;
		}
		// 手動編集でもファイルを開く前に作品外へのリンクを拒否する。
		const std::expected<std::vector<Persistence::FMissingAsset>, Persistence::FDocumentError> Missing =
		    Session.InspectAssets();
		if (!Missing || std::ranges::contains(*Missing, Id, &Persistence::FMissingAsset::AssetId))
		{
			return false;
		}
		const QString Path = QString::fromStdWString((Session.FilePath().parent_path() / Asset->RelativePath).wstring());
		if (Asset->Kind == Core::EAssetKind::Mesh)
		{
			return !ReadMesh(Path).empty();
		}
		QImageReader Reader(Path, "png");
		Reader.setAutoDetectImageFormat(false);
		if (!Sheet)
		{
			return !Reader.read().isNull();
		}
		const QSize Size = Reader.size();
		return Size.isValid() && Sheet->CanDivide(std::uint32_t(Size.width()), std::uint32_t(Size.height()));
	}
}
