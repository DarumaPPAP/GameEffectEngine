#pragma once
#include "Simulation.h"
#include <QWidget>
#include <optional>

namespace GEE::Editor
{
	/** Editor先行版の正面表示。作品を所有せず、変換済みのCPU評価結果を表示する。 */
	class FComposition final : public QWidget
	{
	public:
		/** 確定作品または比較用作品の変更時に再変換する。 */
		void SetDocument(const Core::FEffectDocument& Document);
		/** 作品開始からの秒数を指定する。 */
		void Seek(double TimeSeconds);
		/** グリッドの表示を切り替える。 */
		void SetGrid(bool bEnabled);
		/** 全体表示を1とした倍率を表示だけに適用する。 */
		void SetZoom(double Scale);
		/** 表示言語の変更だけでは作品を再評価しない。 */
		void SetErrorText(const QString& Text);

	protected:
		void paintEvent(QPaintEvent*) override;

	private:
		std::optional<Simulation::FSimulation> Compiled;
		Simulation::FFrame Frame;
		bool bError = false;
		QString ErrorText;
		double Aspect = 1;
		double Zoom = 1;
		bool bGrid = true;
	};
}
