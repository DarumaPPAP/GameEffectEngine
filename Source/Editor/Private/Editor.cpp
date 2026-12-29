#include "Composition.h"
#include "EditSession.h"
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFileInfo>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QMenu>
#include <QKeySequence>
#include <QCoreApplication>
#include <QColor>
#include <QStyleOptionViewItem>
#include <span>
#include <QFormLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QMenuBar>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QStatusBar>
#include <QStyledItemDelegate>
#include <QTableWidget>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <variant>

namespace GEE::Editor
{
	using namespace Core;
	using namespace Application;
	using namespace Persistence;
	using namespace Editing;

#ifdef GEE_SMOKE
	int RunSmokeTest(QMainWindow& Window);
#endif

	namespace
	{
		// 時間軸の目盛と層の発生区間は同じ作品秒の範囲を使う。
		class FBar final : public QStyledItemDelegate
		{
		public:
			using QStyledItemDelegate::QStyledItemDelegate;
			double Progress = 0;

			void paint(QPainter* Painter, const QStyleOptionViewItem& Option,
			           const QModelIndex& Index) const override
			{
				const QRect R = Option.rect;
				const int X = R.left();
				const int W = R.width();
				Painter->save();
				Painter->setClipRect(R);
				Painter->fillRect(R, QColor("#1c1d21"));
				for (int I = 0; I <= 10; ++I)
				{
					Painter->fillRect(X + W * I / 10, R.top(), 1, R.height(), QColor("#35363b"));
				}
				const int Start = qRound(Index.data(Qt::UserRole).toDouble() * W);
				const int End = qRound(Index.data(Qt::UserRole + 1).toDouble() * W);
				const QColor Color = Index.data(Qt::UserRole + 2).value<QColor>();
				Painter->fillRect(X + Start, R.top() + 4, End - Start, R.height() - 8, Color.darker(165));
				Painter->fillRect(X + Start, R.top() + 4, End - Start, 2, Color);
				Painter->fillRect(X + qRound(Progress * W), R.top(), 2, R.height(), QColor("#5fc0ff"));
				Painter->restore();
			}
		};

		class FEditor final : public QMainWindow
		{
		public:
			explicit FEditor(FLoadedDocument Loaded)
			    : Presets(Loaded.Document), Session(std::make_unique<FEditSession>(std::move(Loaded)))
			{
				resize(1380, 860);
				Title->setTextFormat(Qt::PlainText);
				Info->setTextFormat(Qt::PlainText);
				setDockOptions(AllowTabbedDocks | AllowNestedDocks);
				setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
				setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);
				QMenu* File = menuBar()->addMenu("ファイル");
				File->addAction("開く…", QKeySequence::Open, this, &FEditor::Open);
				File->addAction("保存", QKeySequence::Save, this, [this]() { Save(false); });
				File->addAction("名前を付けて保存…", QKeySequence::SaveAs, this, [this]() { Save(true); });
				QMenu* Edit = menuBar()->addMenu("編集");
				QAction* Undo = Edit->addAction("取り消し", QKeySequence::Undo, this,
				                                 [this]() { Finish(Session->Undo()); });
				Undo->setObjectName("Undo");
				QAction* Redo = Edit->addAction("やり直し", QKeySequence::Redo, this,
				                                 [this]() { Finish(Session->Redo()); });
				Redo->setObjectName("Redo");
				View = menuBar()->addMenu("ウィンドウ");
				QToolBar* Tools = addToolBar("ツール");
				Tools->setMovable(false);
				Tools->addWidget(new QLabel("   GEE    /    EDITOR     "));
				Tools->addAction(Undo);
				Tools->addAction(Redo);
				Tools->addSeparator();
				Tools->addAction("前のコマ", this, [this]() { Step(-1); });
				Play = Tools->addAction("▶  再生", this, &FEditor::Toggle);
				Play->setShortcut(QKeySequence(Qt::Key_Space));
				Tools->addAction("次のコマ", this, [this]() { Step(1); });
				QAction* Grid = Tools->addAction("グリッド");
				Grid->setCheckable(true);
				Grid->setChecked(true);
				connect(Grid, &QAction::toggled, Canvas, &FComposition::SetGrid);
				Tools->addSeparator();
				Tools->addWidget(new QLabel("     標準   /   2D 正面   ·   CPU Preview"));
				QWidget* Center = new QWidget;
				QVBoxLayout* Layout = new QVBoxLayout(Center);
				Layout->setContentsMargins(0, 0, 0, 0);
				Layout->addWidget(Title);
				Layout->addWidget(Canvas, 1);
				Canvas->setMinimumSize(320, 200);
				setCentralWidget(Center);
				BuildProject();
				BuildControls();
				BuildTimeline();
				connect(&Timer, &QTimer::timeout, this, [this]()
				{
					const double Seconds = std::fmod(Start + static_cast<double>(Clock.elapsed()) / 1000., Document().DurationSeconds);
					Cursor->setValue(qRound(Seconds * Cursor->maximum() / Document().DurationSeconds));
				});
				Cursor->setValue(4700);
				Refresh();
			}

		protected:
			void closeEvent(QCloseEvent* Event) override
			{
				if (!CanLeave())
				{
					Event->ignore();
				}
			}

		private:
			const FEffectDocument& Document() const
			{
				return Session->Document();
			}

			QWidget* Panel(const QString& PanelName, Qt::DockWidgetArea Area, int Width)
			{
				QDockWidget* Dock = new QDockWidget(PanelName, this);
				QWidget* Body = new QWidget;
				Body->setMinimumWidth(Width);
				Dock->setWidget(Body);
				addDockWidget(Area, Dock);
				View->addAction(Dock->toggleViewAction());
				return Body;
			}

			void BuildProject()
			{
				QVBoxLayout* Project = new QVBoxLayout(Panel("プロジェクト", Qt::LeftDockWidgetArea, 205));
				Project->addWidget(Info);
				Info->setWordWrap(true);
				QPushButton* Load = new QPushButton("作品を開く…");
				QPushButton* Write = new QPushButton("作品を保存");
				Project->addWidget(Load);
				Project->addWidget(Write);
				connect(Load, &QPushButton::clicked, this, &FEditor::Open);
				connect(Write, &QPushButton::clicked, this, [this]() { Save(false); });
				Project->addStretch();
				QVBoxLayout* Library = new QVBoxLayout(Panel("エフェクト＆プリセット", Qt::LeftDockWidgetArea, 205));
				Library->addWidget(new QLabel("レイヤーを追加"));
				for (const FEffectLayer& Layer : Presets.Layers)
				{
					QPushButton* Add = new QPushButton("＋   " + QString::fromStdString(Layer.Name));
					Library->addWidget(Add);
					connect(Add, &QPushButton::clicked, this, [this, Layer]()
					{
						ApplyCommand(FAdd{Layer});
					});
				}
				Library->addStretch();
			}

			void BuildControls()
			{
				QFormLayout* Form = new QFormLayout(Panel("エフェクトコントロール", Qt::RightDockWidgetArea, 268));
				Form->setVerticalSpacing(10);
				Form->addRow("レイヤー", Name);
				Form->addRow(Visible, Locked);
				Form->addRow("発生数", Count);
				Form->addRow("発光", Intensity);
				Form->addRow("色　R", Red);
				Form->addRow("　　G", Green);
				Form->addRow("　　B", Blue);
				Count->setObjectName("BurstCount");
				Locked->setObjectName("Lock");
				Halve->setObjectName("Halve");
				Accept->setObjectName("Accept");
				Count->setDecimals(0);
				Count->setRange(0, 4294967295.);
				Intensity->setRange(0, 1000);
				for (QDoubleSpinBox* Field : {Red, Green, Blue})
				{
					Field->setRange(0, 1);
					Field->setSingleStep(.05);
				}
				connect(Locked, &QCheckBox::clicked, this, [this](bool bOn)
				{
					Finish(Session->SetLock({Target(), {}}, bOn));
				});
				connect(Visible, &QCheckBox::clicked, this, [this](bool bOn)
				{
					ApplyCommand(FSet{Target(), "visible", "bool", bOn});
				});
				connect(Name, &QLineEdit::editingFinished, this, [this]()
				{
					if (Name->isModified())
					{
						Name->setModified(false);
						ApplyCommand(FSet{Target(), "name", "text", Name->text().toStdString()});
					}
				});
				connect(Count, &QDoubleSpinBox::valueChanged, this, [this](double Value)
				{
					ApplyCommand(FSet{Target(), "emit.count", "count", static_cast<std::uint32_t>(Value)});
				});
				Bind(Intensity, "surface.emission");
				Bind(Red, "surface.color.r");
				Bind(Green, "surface.color.g");
				Bind(Blue, "surface.color.b");
				QVBoxLayout* Assistant = new QVBoxLayout(Panel("AI アシスタント  /  固定提案", Qt::RightDockWidgetArea, 268));
				Assistant->addWidget(Proposal);
				Assistant->addWidget(Halve);
				Assistant->addWidget(Accept);
				Assistant->addWidget(Discard);
				Assistant->addStretch();
				connect(Halve, &QPushButton::clicked, this, &FEditor::Propose);
				connect(Accept, &QPushButton::clicked, this, [this]() { Finish(Session->Accept(Request)); });
				connect(Discard, &QPushButton::clicked, this, [this]()
				{
					Session->Discard();
					Refresh();
				});
			}

			void Bind(QDoubleSpinBox* Field, const std::string& Property)
			{
				connect(Field, &QDoubleSpinBox::valueChanged, this, [this, Property](double Value)
				{
					ApplyCommand(FSet{Target(), Property, "ratio", Value});
				});
			}
			void BuildTimeline()
			{
				QVBoxLayout* Layout = new QVBoxLayout(Panel("レイヤー   /   タイムライン", Qt::BottomDockWidgetArea, 400));
				QHBoxLayout* Ruler = new QHBoxLayout;
				Stamp->setFixedWidth(223);
				Ruler->addWidget(Stamp);
				Ruler->addWidget(Cursor);
				Cursor->setRange(0, 10000);
				Cursor->setObjectName("Seek");
				Layout->addLayout(Ruler);
				Layout->addWidget(Rows);
				Rows->setMinimumHeight(112);
				Rows->setMaximumHeight(185);
				Rows->setColumnCount(2);
				Rows->horizontalHeader()->hide();
				Rows->verticalHeader()->hide();
				Rows->setColumnWidth(0, 227);
				Rows->horizontalHeader()->setStretchLastSection(true);
				Rows->setSelectionBehavior(QAbstractItemView::SelectRows);
				Rows->setSelectionMode(QAbstractItemView::SingleSelection);
				Rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
				Rows->setShowGrid(false);
				Bars = new FBar(Rows);
				Rows->setItemDelegateForColumn(1, Bars);
				connect(Rows, &QTableWidget::currentCellChanged, this, [this](int Row)
				{
					if (Row >= 0 && Session->Select({Document().Layers.at(static_cast<std::size_t>(Row)).LayerId}))
					{
						Inspect();
						ShowDocument();
					}
				});
				connect(Cursor, &QSlider::valueChanged, this, [this]() { Seek(); });
				connect(Cursor, &QSlider::sliderPressed, this, &FEditor::Stop);
			}

			FLayerId Target() const
			{
				const FScope Scope = Session->Scope();
				return Scope.Selection.empty() ? FLayerId{} : Scope.Selection.back();
			}

			void ApplyCommand(const FCommand& Command)
			{
				Finish(Session->Edit(std::span<const FCommand>(&Command, 1)));
			}

			void Finish(const FEditResult& Result)
			{
				if (!Result)
				{
					statusBar()->showMessage(QString::fromStdString(Result.error().Reason), 5000);
				}
				Refresh();
			}

			void Refresh()
			{
				const QSignalBlocker Block(Rows);
				const FEffectDocument& Doc = Document();
				const QString Label = QString::fromStdString(Doc.Name);
				setWindowTitle(Label + (Session->IsDirty() ? " *" : "") + "   —   GameEffectEngine Editor");
				Title->setText("   コンポジション     /     " + Label);
				Info->setText(Label + QString("\n\n%1 × %2     %3 fps\n%4 秒    /    %5 レイヤー")
				    .arg(Doc.Resolution[0]).arg(Doc.Resolution[1]).arg(Doc.FramesPerSecond)
				    .arg(Doc.DurationSeconds).arg(Doc.Layers.size()));
				Rows->setRowCount(0);
				const std::array<QColor, 4> Colors{QColor("#f4ab65"), QColor("#68b9f5"),
				                                   QColor("#bc97ee"), QColor("#66cbb8")};
				int Selected = 0;
				const FLayerId Id = Target();
				for (const FEffectLayer& Layer : Doc.Layers)
				{
					const int Row = Rows->rowCount();
					Rows->insertRow(Row);
					const QColor Tint = Colors[static_cast<std::size_t>(Row) % Colors.size()];
					const bool bLocked = std::ranges::contains(Session->Scope().Locks, FLock{Layer.LayerId, {}});
					QTableWidgetItem* Item = new QTableWidgetItem(QString("  %1    %2   %3%4").arg(Row + 1)
					    .arg(Layer.bIsVisible ? "●" : "○", QString::fromStdString(Layer.Name), bLocked ? "  [鍵]" : ""));
					Item->setForeground(Tint);
					Rows->setItem(Row, 0, Item);
					QTableWidgetItem* Bar = new QTableWidgetItem;
					Bar->setData(Qt::UserRole, Layer.StartTimeSeconds / Doc.DurationSeconds);
					Bar->setData(Qt::UserRole + 1, Layer.EndTimeSeconds / Doc.DurationSeconds);
					Bar->setData(Qt::UserRole + 2, Tint);
					Rows->setItem(Row, 1, Bar);
					if (Layer.LayerId == Id)
					{
						Selected = Row;
					}
				}
				if (!Doc.Layers.empty())
				{
					Rows->setCurrentCell(Selected, 0);
					Session->Select({Doc.Layers[static_cast<std::size_t>(Selected)].LayerId}).value();
				}
				Inspect();
				ShowDocument();
			}

			void Inspect()
			{
				const bool bSelected = Rows->currentRow() >= 0;
				const bool bLocked = std::ranges::contains(Session->Scope().Locks, FLock{Target(), {}});
				Locked->setChecked(bLocked);
				Locked->setEnabled(bSelected);
				Visible->setEnabled(bSelected && !bLocked);
				Name->setEnabled(bSelected && !bLocked);
				const FEffectLayer* Layer = bSelected ? &Document().Layers.at(static_cast<std::size_t>(Rows->currentRow())) : nullptr;
				const FBurstEmission* Burst = Layer ? std::get_if<FBurstEmission>(&Layer->Emission) : nullptr;
				Visible->setChecked(Layer && Layer->bIsVisible);
				Name->setText(Layer ? QString::fromStdString(Layer->Name) : QString());
				const auto Set = [](QDoubleSpinBox* Field, double Value, bool bEnabled)
				{
					const QSignalBlocker Block(Field);
					Field->setKeyboardTracking(false);
					Field->setEnabled(bEnabled);
					Field->setValue(Value);
				};
				Set(Count, Burst ? Burst->BurstCount : 0, Burst && !bLocked);
				Set(Intensity, Layer ? Layer->Surface.Emission : 0, Layer && !bLocked);
				Set(Red, Layer ? Layer->Surface.Color[0] : 0, Layer && !bLocked);
				Set(Green, Layer ? Layer->Surface.Color[1] : 0, Layer && !bLocked);
				Set(Blue, Layer ? Layer->Surface.Color[2] : 0, Layer && !bLocked);
				const bool bPending = Session->Candidate(false) != nullptr;
				Halve->setEnabled(Burst && Burst->BurstCount && !bLocked && !bPending);
				Accept->setEnabled(bPending);
				Discard->setEnabled(bPending);
				Proposal->setText(bPending && Burst ? QString("提案を表示中　%1 → %2 個")
				    .arg(Burst->BurstCount).arg(Burst->BurstCount / 2) : (Burst ? QString("選択中の層で変更を試す") : QString("一括発生の層を選択")));
			}

			void Propose()
			{
				const std::expected<std::string, FValidationError> Id = Session->BeginRequest(EMode::Edit);
				if (!Id)
				{
					statusBar()->showMessage(QString::fromStdString(Id.error().Reason), 4000);
					return;
				}
				Request = *Id;
				const std::array<FCommand, 1> Commands{FSet{Target(), "emit.count", "count",
				                                            static_cast<std::uint32_t>(Count->value()) / 2}};
				Finish(Session->Propose(Request, Commands));
			}

			void ShowDocument()
			{
				if (Session->Candidate(false))
				{
					const std::expected<FEffectDocument, FValidationError> Candidate = Session->Preview(false);
					if (Candidate)
					{
						Canvas->SetDocument(*Candidate);
						Seek();
						return;
					}
				}
				Canvas->SetDocument(Document());
				Seek();
			}

			double Time() const
			{
				return std::min(std::max(0., Document().DurationSeconds - 1e-9),
				                Document().DurationSeconds * Cursor->value() / Cursor->maximum());
			}

			void Seek()
			{
				Bars->Progress = static_cast<double>(Cursor->value()) / Cursor->maximum();
				Rows->viewport()->update();
				Stamp->setText(QString("  %1 s    /    %2 s").arg(Time(), 0, 'f', 3).arg(Document().DurationSeconds));
				Canvas->Seek(Time());
			}

			void Step(int Delta)
			{
				Stop();
				const double Frames = Document().DurationSeconds * Document().FramesPerSecond;
				const double Position = std::clamp((std::round(Time() * Document().FramesPerSecond) + Delta) / Frames, 0., 1.);
				Cursor->setValue(qRound(Position * Cursor->maximum()));
			}

			void Stop()
			{
				Timer.stop();
				Play->setText("▶  再生");
			}

			void Toggle()
			{
				if (Timer.isActive())
				{
					Stop();
					return;
				}
				Start = Time();
				Clock.start();
				Timer.start(16);
				Play->setText("Ⅱ  停止");
			}

			bool Save(bool bNew)
			{
				Stop();
				QString Path;
				if (bNew || bSample)
				{
					Path = QFileDialog::getSaveFileName(this, "新しいファイルに保存", "Effect.gee.json",
					                                    "GameEffectEngine (*.json)");
					if (Path.isEmpty())
					{
						return false;
					}
					if (!Path.endsWith(".json", Qt::CaseInsensitive))
					{
						Path += ".gee.json";
					}
					if (QFileInfo::exists(Path))
					{
						QMessageBox::warning(this, "保存", "別名保存では新しいファイル名を指定してください。");
						return false;
					}
				}
				const std::expected<void, FDocumentError> Result = Session->Save(std::filesystem::path(Path.toStdWString()));
				if (!Result)
				{
					QMessageBox::warning(this, "保存", QString::fromStdString(Result.error().Reason));
					return false;
				}
				bSample = false;
				Refresh();
				statusBar()->showMessage("確定した作品を保存しました", 3000);
				return true;
			}

			bool CanLeave()
			{
				Stop();
				if (!Session->IsDirty())
				{
					return true;
				}
				const QMessageBox::StandardButton Choice = QMessageBox::question(this, "未保存の変更",
				    "変更を保存しますか？", QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
				return Choice == QMessageBox::Discard || (Choice == QMessageBox::Save && Save(false));
			}

			void Open()
			{
				if (!CanLeave())
				{
					return;
				}
				const QString Path = QFileDialog::getOpenFileName(this, "作品を開く", {}, "GameEffectEngine (*.json)");
				if (Path.isEmpty())
				{
					return;
				}
				std::expected<FLoadedDocument, FDocumentError> Next = LoadDocument(std::filesystem::path(Path.toStdWString()));
				if (!Next)
				{
					QMessageBox::warning(this, "読込", QString::fromStdString(Next.error().Reason));
					return;
				}
				for (const FEffectLayer& Layer : Next->Document.Layers)
				{
					if (!std::holds_alternative<FArcShape>(Layer.Shape) && !std::holds_alternative<FPlaneShape>(Layer.Shape))
					{
						QMessageBox::warning(this, "読込", "先行版で表示できる形状は円形と平面です。");
						return;
					}
				}
				Session = std::make_unique<FEditSession>(std::move(*Next));
				bSample = false;
				Cursor->setValue(0);
				Refresh();
			}

			FEffectDocument Presets;
			std::unique_ptr<FEditSession> Session;
			bool bSample = true;
			std::string Request;
			QMenu* View = nullptr;
			QAction* Play = nullptr;
			FComposition* Canvas = new FComposition;
			QLabel* Title = new QLabel;
			QLabel* Info = new QLabel;
			QLineEdit* Name = new QLineEdit;
			QCheckBox* Visible = new QCheckBox("表示");
			QCheckBox* Locked = new QCheckBox("ロック");
			QDoubleSpinBox* Count = new QDoubleSpinBox;
			QDoubleSpinBox* Intensity = new QDoubleSpinBox;
			QDoubleSpinBox* Red = new QDoubleSpinBox;
			QDoubleSpinBox* Green = new QDoubleSpinBox;
			QDoubleSpinBox* Blue = new QDoubleSpinBox;
			QLabel* Proposal = new QLabel;
			QPushButton* Halve = new QPushButton("発生数を半分にする");
			QPushButton* Accept = new QPushButton("提案を適用");
			QPushButton* Discard = new QPushButton("破棄");
			QTableWidget* Rows = new QTableWidget;
			FBar* Bars = nullptr;
			QSlider* Cursor = new QSlider(Qt::Horizontal);
			QLabel* Stamp = new QLabel;
			QTimer Timer;
			QElapsedTimer Clock;
			double Start = 0;
		};
	}
	int Run()
	{
		const QString File = QCoreApplication::applicationDirPath() + "/SolarBurst.gee.json";
		std::expected<FLoadedDocument, FDocumentError> Loaded = LoadDocument(std::filesystem::path(File.toStdWString()));
		if (!Loaded)
		{
			qCritical("%s", Loaded.error().Reason.c_str());
			if (QCoreApplication::arguments().contains("--smoke-test"))
			{
				return 2;
			}
			QMessageBox::critical(nullptr, "GameEffectEngine", QString::fromStdString(Loaded.error().Reason));
			return 2;
		}
		FEditor Window(std::move(*Loaded));
		Window.show();
#ifdef GEE_SMOKE
		if (QCoreApplication::arguments().contains("--smoke-test"))
		{
			return RunSmokeTest(Window);
		}
#endif
		return QApplication::exec();
	}
}

int main(int Count, char** Arguments)
{
	QApplication App(Count, Arguments);
	App.setStyle("Fusion");
	// Windows に日本語の追加フォントがない場合も、同梱書体で表示する。
	const QString FontPath = QApplication::applicationDirPath() + "/BIZUDPGothic-Regular.ttf";
	if (QFileInfo::exists(FontPath))
	{
		QFontDatabase::addApplicationFont(FontPath);
	}
	App.setStyleSheet(R"(
		QWidget { font-family: "Yu Gothic UI", "BIZ UDPGothic", "Segoe UI"; font-size: 13px; color: #d7d9df; background: #25262a; }
		QMainWindow, QMainWindow::separator { background: #141519; }
		QMainWindow::separator { width: 4px; height: 4px; }
		QDockWidget::title { background: #2c2d32; padding: 8px; border-bottom: 1px solid #494b53; }
		QToolBar, QMenuBar { background: #202125; spacing: 5px; padding: 4px; border: none; }
		QToolButton, QPushButton { background: #34363d; padding: 6px 10px; border-radius: 3px; }
		QToolButton:hover, QPushButton:hover, QMenu::item:selected { background: #375675; }
		QPushButton:disabled, QDoubleSpinBox:disabled { color: #83858d; background: #2b2c31; }
		QLabel { padding: 4px; }
		QLineEdit, QDoubleSpinBox { background: #191a1e; color: #70c4ff; padding: 4px; border: 1px solid #393b42; }
		QTableWidget { border: 0; background: #202125; selection-background-color: #324961; selection-color: #f4f9ff; }
		QTableWidget::item:selected { color: #f4f9ff; background: #324961; }
		QSlider::groove:horizontal { height: 4px; background: #42454c; }
		QSlider::sub-page:horizontal { background: #367db3; }
		QSlider::handle:horizontal { width: 10px; margin: -6px 0; background: #66bcff; border-radius: 2px; }
		QCheckBox::indicator:checked { background: #4598e5; border: 2px solid #aad9ff; }
		QCheckBox::indicator:unchecked { background: #191a1e; border: 1px solid #61646c; }
	)");
	return GEE::Editor::Run();
}
