#pragma once
#include "Simulation.h"
#include <QWidget>
#include <QPointF>
#include <optional>
#ifdef GEE_GPU_PREVIEW
#include "PreviewRenderer.h"
#include <QImage>
#include <vector>
#include <memory>
#endif

namespace GEE::Editor
{
	/** Editor先行版の3D透視・2D正面表示。作品を所有せず、変換済みのCPU評価結果を表示する。 */
	class FComposition final : public QWidget
	{
	public:
#ifdef GEE_GPU_PREVIEW
		/** 初回表示の前に設定する。切替は次の起動時に反映する。 */
		void SetBackend(const QString& Name);
		QPaintEngine* paintEngine() const override;
		bool event(QEvent* Event) override;
#endif
		/** 確定作品または比較用作品の変更時に再変換する。 */
		void SetDocument(const Core::FEffectDocument& Document);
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
#ifdef GEE_GPU_PREVIEW
		void PaintGpu();
		QString Backend;
		std::unique_ptr<Rendering::FPreviewRenderer> Renderer;
		std::vector<Rendering::FPreviewInstance> Instances;
		std::vector<Rendering::FPreviewBatch> Batches;
		std::vector<std::size_t> Order;
		QImage Guides;
		bool bFailed = false;
#endif
		std::optional<Simulation::FSimulation> Compiled;
		Simulation::FFrame Frame;
		bool bError = false;
		QString ErrorText;
		double Aspect = 1;
		double Zoom = 1;
		bool bGrid = true;
		bool bPerspective = true;
		QPointF Previous;
		static constexpr double InitialYaw = 0.48;
		static constexpr double InitialPitch = 0.39;
		double Yaw = InitialYaw;
		double Pitch = InitialPitch;
	};
}
