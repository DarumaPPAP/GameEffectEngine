#pragma once
#include "Simulation.h"
#include <QWidget>
#include <QPointF>
#include <optional>
#include "MeshGeometry.h"
#include "PreviewRenderer.h"
#include <array>
#include <QImage>
#include <vector>
#include <unordered_map>
#include <string>
#include <memory>

namespace GEE::Editor
{
	/** Editor先行版の3D透視・2D正面表示。作品を所有せず、変換済みのCPU評価結果を表示する。 */
	class FComposition final : public QWidget
	{
	public:
		/** 初回表示の前に設定する。切替は次の起動時に反映する。 */
		void SetBackend(const QString& Name);
		QPaintEngine* paintEngine() const override;
		bool event(QEvent* Event) override;
		/** 確定作品または比較用作品の変更時に再変換する。 */
		void SetDocument(const Core::FEffectDocument& Document);
		/** 作品切替時に画像とメッシュの登録を解除する。 */
		void ClearAssets();
		/** 取込済みの三角形を作品の素材IDで登録する。 */
		void AddMesh(const Core::FAssetId& Id, FMeshVertices Vertices);
		/** 画像寸法を各セルに等分できるか確認する。 */
		bool CanDivide(const Core::FAssetId& Id, const Core::FSpriteSheet& Sheet) const;
		/** 読込済みの素材を作品内の ID で共有する。 */
		void AddImage(const Core::FAssetId& Id, const QImage& Image);
		/** 素材が描画用の一覧にあるかを返す。 */
		bool HasAsset(const Core::FAssetId& Id) const
		{
			return ImageIndices.contains(Id.Value) || MeshIndices.contains(Id.Value);
		}
		/** 作品開始からの秒数を指定する。 */
		void Seek(double TimeSeconds);
		/** 表示方式を変更する。作品の編集中は角度を維持する。 */
		void SetPerspective(bool bEnabled);
		/** 原点を注視した初期角度に戻す。 */
		void ResetCamera();
		/** グリッドの表示を切り替える。 */
		void SetGrid(bool bEnabled);
		/** 全体表示を1とした倍率を表示だけに適用する。 */
		void SetZoom(double Scale);
		/** 表示言語の変更だけでは作品を再評価しない。 */
		void SetErrorText(const QString& Text);

	protected:
		void mousePressEvent(QMouseEvent* Event) override;
		void mouseMoveEvent(QMouseEvent* Event) override;
		void mouseDoubleClickEvent(QMouseEvent* Event) override;
		void paintEvent(QPaintEvent*) override;

	private:
		static constexpr std::size_t PreviewCapacity = 100000;
		QString Backend;
		std::unique_ptr<Rendering::FPreviewRenderer> Renderer;
		std::vector<Rendering::FPreviewInstance> Instances;
		std::vector<Rendering::FPreviewBatch> Batches;
		std::vector<std::size_t> Order;
		std::unordered_map<std::string, std::size_t> ImageIndices;
		std::vector<QImage> Images;
		std::unordered_map<std::string, std::size_t> MeshIndices;
		std::array<std::size_t, 3> SolidIndices{};
		std::vector<FMeshVertices> Meshes;
		std::size_t UploadedMeshes = 0;
		std::size_t Uploaded = 0;
		QImage Guides;
		bool bFailed = false;
		std::optional<Simulation::FSimulation> Compiled;
		Simulation::FFrame Frame;
		bool bError = false;
		QString ErrorText;
		double Aspect = 1;
		double Zoom = 1;
		bool bGrid = true;
		bool bPerspective = true;
		QPointF Previous;
		QPointF Pan;
		static constexpr double InitialYaw = 0.48;
		static constexpr double InitialPitch = 0.39;
		double Yaw = InitialYaw;
		double Pitch = InitialPitch;
	};
}
