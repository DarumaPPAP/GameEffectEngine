#include "AssetChecks.h"
#include "Composition.h"
#include "DocumentValidation.h"
#include "McpConnection.h"
#include "LocalModel.h"
#include "ProposalChannel.h"
#include <QJsonDocument>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <string_view>
#include "CurveEditor.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QImageReader>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QListWidget>
#include <QLocale>
#include <QMimeData>
#include <QByteArray>
#include <QUuid>
#include <QWheelEvent>
#include <vector>
#include "ProjectSetup.h"
#include <QDir>
#include <QStringList>
#include <QStackedWidget>
#include "Localization.h"
#include "TimeRuler.h"
#include <QMouseEvent>
#include <QActionGroup>
#include <QInputMethodEvent>
#include <QItemSelectionModel>
#include <QModelIndex>
#include <QKeyEvent>
#include <limits>
#include <QPointer>
#include <QSettings>
#include <QScreen>
#include <QStyle>
#include <QToolButton>
#include <QRadioButton>
#include <QVariant>
#include <QScrollBar>
#include <optional>
#include <QEvent>
#include <QSizePolicy>
#include <QAbstractButton>
#include <QPixmap>
#include <QIcon>
#include <QComboBox>
#include <QRadialGradient>
#include <QPalette>
#include <QList>
#include <QPolygon>
#include <QScrollArea>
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
#include <QGridLayout>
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
#include <map>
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
		const QString AssetFormat = QStringLiteral("application/x-gameeffectengine-asset");

		// 同名の素材を区別し、ドラッグにパスや素材本体を含めない。
		class FAssetList final : public QListWidget
		{
		public:
			// 作品間で同じ素材IDが使われるため、読込ごとに固定長の識別子を付ける。
			QByteArray DragPrefix;

		protected:
			QStringList mimeTypes() const override
			{
				return {AssetFormat};
			}

			QMimeData* mimeData(const QList<QListWidgetItem*>& Items) const override
			{
				if (Items.size() != 1)
				{
					return nullptr;
				}
				QMimeData* Data = new QMimeData;
				Data->setData(AssetFormat, DragPrefix + Items.front()->data(Qt::UserRole).toByteArray());
				return Data;
			}
		};

		class FAssetSlot final : public QComboBox
		{
		public:
			explicit FAssetSlot(const FAssetList& InSource) : Source(InSource)
			{
			}

		protected:
			void dragEnterEvent(QDragEnterEvent* Event) override
			{
				if (DropIndex(Event) >= 0)
				{
					Event->acceptProposedAction();
				}
			}

			void dropEvent(QDropEvent* Event) override
			{
				const int Index = DropIndex(Event);
				if (Index >= 0)
				{
					// 選択操作と同じ検査・確定経路で、割当できた場合だけ受け付ける。
					const QString Id = itemData(Index).toString();
					activated(Index);
					if (currentData().toString() == Id)
					{
						Event->acceptProposedAction();
					}
				}
			}

		private:
			const FAssetList& Source;

			int DropIndex(const QDropEvent* Event) const
			{
				const QByteArray Payload = Event->mimeData()->data(AssetFormat);
				if (!Payload.startsWith(Source.DragPrefix))
				{
					return -1;
				}
				const QString Id = QString::fromUtf8(Payload.sliced(Source.DragPrefix.size()));
				return isEnabled() && isVisible() && !Id.isEmpty() ? findData(Id) : -1;
			}
		};

		QIcon PresetIcon(const FEffectLayer& Layer)
		{
			QPixmap Image(56, 56);
			Image.setDevicePixelRatio(2);
			Image.fill(QColor("#171a20"));
			QPainter Painter(&Image);
			Painter.setRenderHint(QPainter::Antialiasing);
			Painter.translate(14, 14);
			const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape);
			if (const FLineShape* Line = std::get_if<FLineShape>(&Layer.Shape))
			{
				Painter.setPen(QPen(QColor("#7bcaff"), 1.5));
				if (Line->Kind == ELineKind::Line)
				{
					Painter.drawLine(-8, 8, 8, -8);
				}
				else
				{
					Painter.drawPolyline(QPolygon{QPoint(-9, 5), QPoint(0, -5), QPoint(9, 5)});
				}
			}
			else if (const FSolidShape* Solid = std::get_if<FSolidShape>(&Layer.Shape))
			{
				Painter.setPen(QPen(QColor("#99d7ff"), 1.2));
				if (Solid->Kind == ESolidKind::Sphere)
				{
					Painter.drawEllipse(QPointF(), 10., 10.);
					Painter.drawEllipse(QPointF(), 4., 10.);
				}
				else
				{
					const int Top = Solid->Kind == ESolidKind::Cone ? 0 : 9;
					Painter.drawLine(-9, 7, -Top, -8);
					Painter.drawLine(9, 7, Top, -8);
					Painter.drawEllipse(QPoint(0, 7), 9, 3);
					Painter.drawEllipse(QPoint(0, -8), Top, Top / 3);
				}
			}
			else if (!Arc && std::holds_alternative<FSingleEmission>(Layer.Emission))
			{
				Painter.fillRect(QRect(-8, -8, 16, 16), QColor("#cccfe8"));
			}
			else if (!Arc)
			{
				Painter.setPen(QPen(QColor("#ffb76e"), 1.4));
				for (int I = 0; I < 12; ++I)
				{
					Painter.drawLine(0, 3, 0, I % 2 ? 7 : 11);
					Painter.rotate(30);
				}
			}
			else if (Arc->Kind == EArcKind::Sector)
			{
				Painter.setBrush(QColor("#ff9956"));
				Painter.setPen(Qt::NoPen);
				Painter.drawPie(-14, -5, 22, 22, 0, 90 * 16);
			}
			else if (Arc->Copies > 1)
			{
				Painter.setPen(QPen(QColor("#ffe292"), 2));
				for (int I = 0; I < 360; I += 60)
				{
					Painter.drawArc(-9, -9, 18, 18, I * 16, 42 * 16);
				}
			}
			else if (Arc->Kind == EArcKind::Ring)
			{
				Painter.setPen(QPen(QColor("#86caff"), 1.5));
				Painter.drawEllipse(QPointF(), 9., 9.);
			}
			else
			{
				QRadialGradient Light(0, 0, 12);
				Light.setColorAt(0, QColor("#fff5fe"));
				Light.setColorAt(.36, QColor("#cb98ff"));
				Light.setColorAt(1, Qt::transparent);
				Painter.setBrush(Light);
				Painter.setPen(Qt::NoPen);
				Painter.drawEllipse(QPointF(), 12., 12.);
			}
			Painter.end();
			return QIcon(Image);
		}

		QIcon MediaIcon(QStyle::StandardPixmap Symbol)
		{
			QPixmap Image = QApplication::style()->standardIcon(Symbol).pixmap(32, 32);
			QPainter Painter(&Image);
			Painter.setCompositionMode(QPainter::CompositionMode_SourceIn);
			Painter.fillRect(Image.rect(), QColor("#92caff"));
			Painter.end();
			return QIcon(Image);
		}

		QString FailureText(const FLocalization& Strings, EDocumentError Code)
		{
			switch (Code)
			{
			case EDocumentError::FileAccess:
				return Strings.Text("Access");
			case EDocumentError::UnsupportedVersion:
				return Strings.Text("Version");
			case EDocumentError::UnsafeAsset:
				return Strings.Text("Asset");
			case EDocumentError::SaveAsAssetMismatch:
				return Strings.Text("SaveAsAssetMismatch");
			case EDocumentError::Conflict:
				return Strings.Text("Conflict");
			case EDocumentError::Verification:
				return Strings.Text("Verify");
			case EDocumentError::Replacement:
				return Strings.Text("Replace");
			case EDocumentError::ConflictAfterReplacement:
				return Strings.Text("Replaced");
			case EDocumentError::BackupCleanup:
				return Strings.Text("Cleanup");
			case EDocumentError::OriginalMovedToBackup:
				return Strings.Text("Backup");
			default:
				return Strings.Text("Invalid");
			}
		}

		void ShowFailure(QWidget* Parent, const FLocalization& Strings, const FDocumentError& Error)
		{
			QMessageBox Dialog(QMessageBox::Warning, "GameEffectEngine", FailureText(Strings, Error.Code),
			    QMessageBox::Ok, Parent);
			Dialog.setTextFormat(Qt::PlainText);
			Dialog.setInformativeText(QString::fromStdString(Error.Location));
			if (Error.Code != EDocumentError::SaveAsAssetMismatch)
			{
				Dialog.setDetailedText(QString::fromStdString(Error.Reason));
			}
			Dialog.exec();
		}

		// 時間軸の目盛と層の発生区間は同じ作品秒の範囲を使う。
		class FBar final : public QStyledItemDelegate
		{
		public:
			FBar(QObject* Parent, const FTimeRuler& InRuler) : QStyledItemDelegate(Parent), Ruler(InRuler)
			{
			}

		private:
			const FTimeRuler& Ruler;

			void paint(QPainter* Painter, const QStyleOptionViewItem& Option,
			           const QModelIndex& Index) const override
			{
				const QRect R = Option.rect;
				const int X = R.left();
				const int W = R.width() - 1;
				Painter->save();
				Painter->setClipRect(R);
				Painter->fillRect(R, QColor(Option.state.testFlag(QStyle::State_Selected) ? "#242e39" : "#1c1d21"));
				for (int I = 0; I <= 10; ++I)
				{
					Painter->fillRect(X + W * I / 10, R.top(), 1, R.height(), QColor("#35363b"));
				}
				const int Start = qRound(Ruler.Display(Index.data(Qt::UserRole).toDouble()) * W);
				const int End = qRound(Ruler.Display(Index.data(Qt::UserRole + 1).toDouble()) * W);
				const QColor Color = Index.data(Qt::UserRole + 2).value<QColor>();
				const int Tail = qRound(Ruler.Display(Index.data(Qt::UserRole + 4).toDouble()) * W);
				if (Tail > End)
				{
					Painter->fillRect(X + End, R.center().y() - 2, Tail - End, 4, Color.darker(190));
				}
				Painter->fillRect(X + Start, R.top() + 4, End - Start, R.height() - 8, Color.darker(136));
				Painter->fillRect(X + Start, R.top() + 4, End - Start, 2, Color);
				const QVariantList Keys = Index.data(Qt::UserRole + 3).toList();
				Painter->setPen(QColor("#22262c"));
				Painter->setBrush(QColor("#edf1f5"));
				for (const QVariant& Key : Keys)
				{
					const int K = X + qRound(Ruler.Display(Key.toDouble()) * W);
					const int Y = R.center().y();
					Painter->drawPolygon(QPolygon{QPoint(K, Y - 5), QPoint(K + 5, Y), QPoint(K, Y + 5), QPoint(K - 5, Y)});
				}
				Painter->fillRect(X + qRound(Ruler.Display(Ruler.Progress) * W), R.top(), 2, R.height(), QColor("#5fc0ff"));
				Painter->restore();
			}
		};

		class FEditor final : public QMainWindow
		{
		public:
			explicit FEditor(FLocalization& Language) : Strings(Language)
			{
				resize(QSize(1460, 920).boundedTo(screen()->availableGeometry().size() - QSize(32, 72)));
				Title->setTextFormat(Qt::PlainText);
				Title->setObjectName("CompositionTitle");
				Title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				setContextMenuPolicy(Qt::PreventContextMenu);
				setDockOptions(AllowTabbedDocks | AllowNestedDocks);
				setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
				setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);
				QMenu* File = BindText(menuBar()->addMenu(QString()), "File", "title");
				QAction* NewAction = BindText(File->addAction(QString(), QKeySequence::New, this, &FEditor::NewProject), "New");
				NewAction->setObjectName("NewProject");
				QAction* OpenProject = BindText(File->addAction(QString(), QKeySequence::Open, this, &FEditor::Open), "Open");
				OpenProject->setObjectName("OpenProject");
				Recent = BindText(File->addMenu(QString()), "Recent", "title");
				Recent->setObjectName("RecentMenu");
				QAction* Sample = BindText(File->addAction(QString(), this, [this]() { OpenPath(SamplePath()); }), "Sample");
				Sample->setObjectName("SampleProject");
				File->addSeparator();
				QAction* SaveAction = BindText(File->addAction(QString(), QKeySequence::Save, this, [this]() { Save(false); }), "Save");
				SaveAction->setObjectName("SaveProject");
				QAction* SaveAsAction = BindText(File->addAction(QString(), QKeySequence::SaveAs, this, [this]() { Save(true); }), "SaveAs");
				QMenu* Edit = BindText(menuBar()->addMenu(QString()), "Edit", "title");
				QAction* Undo = BindText(Edit->addAction(QString(), QKeySequence::Undo, this,
				    [this]() { Finish(Session->Undo()); }), "Undo");
				Undo->setObjectName("Undo");
				QAction* Redo = BindText(Edit->addAction(QString(), QKeySequence::Redo, this,
				    [this]() { RedoEdit(); }), "Redo");
				Redo->setObjectName("Redo");
				Edit->addSeparator();
				Duplicate = BindText(Edit->addAction(QString(), this, [this]() { ApplyCommand(FDuplicate{}); }), "Duplicate");
				Remove = BindText(Edit->addAction(QString()), "Remove");
				connect(Remove, &QAction::triggered, this, [this]()
				{
					std::vector<FCommand> Commands;
					for (const FLayerId& Id : Session->Scope().Selection)
					{
						Commands.emplace_back(FRemove{Id});
					}
					const FEditResult Result = Session->Edit(Commands);
					if (!Result && Result.error().ReferencingLayer)
					{
						const FLayerId& Id = *Result.error().ReferencingLayer;
						const auto Layer = std::ranges::find(Document().Layers, Id, &FEffectLayer::LayerId);
						QMessageBox Dialog(QMessageBox::Warning, Strings.Text("Remove"),
						    Strings.Text("ReferencedBy") + "\n" + QString::fromStdString(Layer->Name) +
						    " [" + QString::fromStdString(Id.Value) + "]", QMessageBox::Ok, this);
						Dialog.setTextFormat(Qt::PlainText);
						Dialog.exec();
						return;
					}
					Finish(Result);
				});
				Up = BindText(Edit->addAction(QString(), this, [this]() { MoveLayer(-1); }), "MoveUp");
				Down = BindText(Edit->addAction(QString(), this, [this]() { MoveLayer(1); }), "MoveDown");
				for (QAction* Action : {Duplicate, Remove, Up, Down})
				{
					Action->setEnabled(false);
				}
				Duplicate->setObjectName("Duplicate");
				Remove->setObjectName("Remove");
				Up->setObjectName("MoveUp");
				Down->setObjectName("MoveDown");
				PropertyLocks = BindText(Edit->addMenu(QString()), "PropertyLocks", "title");
				PropertyLocks->setObjectName("PropertyLocks");
				PropertyLocks->setEnabled(false);
				connect(PropertyLocks, &QMenu::aboutToShow, this, &FEditor::ListPropertyLocks);
				View = BindText(menuBar()->addMenu(QString()), "Window", "title");
				QMenu* Preferences = BindText(menuBar()->addMenu(QString()), "Preferences", "title");
				QMenu* Languages = BindText(Preferences->addMenu(QString()), "Language", "title");
				QActionGroup* Group = new QActionGroup(this);
				for (bool bJapanese : {true, false})
				{
					QAction* Choice = BindText(Languages->addAction(QString()), bJapanese ? "Japanese" : "English");
					Choice->setObjectName(bJapanese ? "ja-JP" : "en-US");
					Choice->setCheckable(true);
					Group->addAction(Choice);
					Choice->setChecked(Strings.IsJapanese() == bJapanese);
					connect(Choice, &QAction::triggered, this, [this, bJapanese]()
					{
						PendingLanguage = bJapanese;
						ApplyLanguage();
					});
				}
				QMenu* Graphics = BindText(Preferences->addMenu(QString()), "GraphicsApi", "title");
				QActionGroup* ApiGroup = new QActionGroup(this);
				const QStringList Apis{"D3D11", "D3D12", "Vulkan"};
				CurrentApi = QSettings().value("PreviewApi", "D3D12").toString();
				if (!Apis.contains(CurrentApi))
				{
					// 旧版の CPU 表示設定を移行する。デバイス作成失敗時には切り替えない。
					CurrentApi = "D3D12";
					QSettings().setValue("PreviewApi", CurrentApi);
				}
				for (const QString& Api : Apis)
				{
					QAction* Choice = Graphics->addAction(Api);
					Choice->setObjectName("Api" + Api);
					Choice->setCheckable(true);
					ApiGroup->addAction(Choice);
					Choice->setChecked(CurrentApi == Api);
					connect(Choice, &QAction::triggered, this, [this, Api]()
					{
						QSettings().setValue("PreviewApi", Api);
						Status("ApiSelected");
					});
				}
				Canvas->SetBackend(CurrentApi);
				QToolBar* Tools = BindText(addToolBar(QString()), "Tools", "windowTitle");
				Tools->setObjectName("ProjectTools");
				Tools->setMovable(false);
				Tools->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
				QLabel* Brand = new QLabel("  GameEffectEngine   ");
				Brand->setObjectName("Brand");
				Tools->addWidget(Brand);
				Tools->addSeparator();
				Tools->addAction(Undo);
				Tools->addAction(Redo);
				Tools->addSeparator();
				QAction* Previous = BindText(Tools->addAction(MediaIcon(QStyle::SP_MediaSkipBackward), QString(),
				    this, [this]() { Step(-1); }), "Previous");
				Play = Tools->addAction(QString(), this, &FEditor::Toggle);
				Play->setObjectName("Play");
				Play->setShortcut(QKeySequence(Qt::Key_Space));
				QAction* NextFrame = BindText(Tools->addAction(MediaIcon(QStyle::SP_MediaSkipForward), QString(),
				    this, [this]() { Step(1); }), "Next");
				QWidget* Spacer = new QWidget;
				Spacer->setStyleSheet("background: transparent;");
				Spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
				Tools->addWidget(Spacer);
				Workspace->setSizeAdjustPolicy(QComboBox::AdjustToContents);
				Workspace->addItems({Strings.Text("Standard"), Strings.Text("Animation"), Strings.Text("Nodes")});
				Workspace->setObjectName("Workspace");
				Tools->addWidget(Workspace);
				QWidget* Center = new QWidget;
				QVBoxLayout* Layout = new QVBoxLayout(Center);
				Layout->setContentsMargins(0, 0, 0, 0);
				Layout->addWidget(Title);
				Layout->addWidget(Canvas, 1);
				QHBoxLayout* Footer = new QHBoxLayout;
				Footer->setContentsMargins(8, 2, 8, 2);
				QCheckBox* Grid = BindText(new QCheckBox, "Grid");
				Grid->setChecked(true);
				connect(Grid, &QCheckBox::toggled, Canvas, &FComposition::SetGrid);
				Footer->addWidget(Grid);
				Zoom = new QComboBox;
				for (int Percent : {50, 75, 100, 150, 200})
				{
					Zoom->addItem(QString::number(Percent) + "%", Percent);
				}
				Zoom->setCurrentIndex(2);
				connect(Zoom, &QComboBox::currentIndexChanged, this, [this](int Index)
				{
					Canvas->SetZoom(Zoom->itemData(Index).toDouble() / 100.);
				});
				Footer->addWidget(Zoom);
				Footer->addStretch();
				Perspective->setObjectName("Perspective");
				Perspective->setChecked(true);
				Canvas->setObjectName("Viewport");
				Grid->setObjectName("Grid");
				Footer->addWidget(BindText(Perspective, "Perspective"));
				QRadioButton* Front = BindText(new QRadioButton, "Front");
				Front->setObjectName("Front");
				Footer->addWidget(Front);
				BindText(Perspective, "OrbitHint", "toolTip");
				connect(Perspective, &QRadioButton::toggled, Canvas, &FComposition::SetPerspective);
				ApiLabel = new QLabel;
				Footer->addWidget(ApiLabel);
				UpdateApiLabel();
				Layout->addLayout(Footer);
				Canvas->setMinimumSize(320, 200);
				Pages->addWidget(BuildStart(NewAction, OpenProject, Sample));
				Pages->addWidget(Center);
				BuildNodes();
				setCentralWidget(Pages);
				ProjectActions = {SaveAction, SaveAsAction, Undo, Redo, Previous, NextFrame, Play};
				for (QAction* Action : ProjectActions)
				{
					Action->setEnabled(false);
				}
				Tools->hide();
				ProjectTools = Tools;
				View->setEnabled(false);
				BuildProject();
				BuildControls();
				BuildTimeline();
				connect(Workspace, &QComboBox::currentIndexChanged, this, [this](int Index)
				{
					const bool bAnimation = Index == 1;
					Pages->setCurrentIndex(Index == 2 ? 2 : 1);
					Rows->setColumnHidden(1, bAnimation);
					Rows->setMaximumWidth(bAnimation ? Stamp->width() + Rows->verticalScrollBar()->sizeHint().width() : QWIDGETSIZE_MAX);
					Animation->setVisible(bAnimation);
					if (bAnimation)
					{
						findChild<QDockWidget*>("Timeline")->show();
					}
					UpdateWorkspace();
				});
				View->addSeparator();
				LoopPlayback = BindText(View->addAction(QString()), "LoopPlayback");
				LoopPlayback->setObjectName("LoopPlayback");
				LoopPlayback->setCheckable(true);
				LoopPlayback->setChecked(true);
				QAction* ResetLayout = BindText(View->addAction(QString()), "ResetLayout");
				ResetLayout->setObjectName("ResetLayout");
				connect(ResetLayout, &QAction::triggered, this, [this]()
				{
					Workspace->setCurrentIndex(0);
					restoreState(DefaultLayout);
				});
				for (QDockWidget* Dock : ProjectDocks)
				{
					Dock->hide();
				}
				setWindowTitle("GameEffectEngine");
				qApp->installEventFilter(this);
				UpdatePlay();
				Canvas->SetErrorText(Strings.Text("PreviewError"));
				connect(&Timer, &QTimer::timeout, this, [this]()
				{
					const double Seconds = Start + static_cast<double>(Clock.elapsed()) / 1000.;
					if (!LoopPlayback->isChecked() && Seconds >= Document().DurationSeconds)
					{
						Stop();
						SetTime(LastFrameTime());
						return;
					}
					SetTime(std::fmod(Seconds, Document().DurationSeconds));
				});
				Pages->setCurrentIndex(0);
			}

		protected:
			bool eventFilter(QObject* Object, QEvent* Event) override
			{
				if (Session && !Timer.isActive() && !CompositionTarget && Event->type() == QEvent::KeyPress &&
				    (Object == Cursor || Object == Rows || Object == Canvas || (Object == this && !focusWidget())))
				{
					const QKeyEvent* Input = static_cast<QKeyEvent*>(Event);
					if (Input->modifiers() == Qt::NoModifier && (Input->key() == Qt::Key_Left || Input->key() == Qt::Key_Right))
					{
						Step(Input->key() == Qt::Key_Left ? -1 : 1);
						return true;
					}
				}
				if (Session && !BarDrag && Object == Cursor && Event->type() == QEvent::Wheel)
				{
					const QWheelEvent* Wheel = static_cast<QWheelEvent*>(Event);
					if (Wheel->angleDelta().y() != 0)
					{
						Cursor->ZoomAt(Wheel->position().x(), Wheel->angleDelta().y());
						Rows->viewport()->update();
					}
					return true;
				}
				if (Session && (BarDrag || Object == BarViewport) && HandleBarInput(Object, Event))
				{
					return true;
				}
				if (Object == Canvas && Event->type() == QEvent::Wheel && Zoom)
				{
					const int Delta = static_cast<QWheelEvent*>(Event)->angleDelta().y();
					Zoom->setCurrentIndex(std::clamp(Zoom->currentIndex() + (Delta > 0) - (Delta < 0), 0, Zoom->count() - 1));
					return true;
				}
				if (Object == Canvas && Event->type() == QEvent::DynamicPropertyChange && ApiLabel)
				{
					UpdateApiLabel();
				}
				if (Event->type() == QEvent::InputMethod)
				{
					const auto* Input = static_cast<QInputMethodEvent*>(Event);
					if (!Input->preeditString().isEmpty())
					{
						CompositionTarget = Object;
					}
					else if (CompositionTarget == Object)
					{
						CompositionTarget.clear();
					}
				}
				if (Event->type() == QEvent::FocusOut && CompositionTarget == Object)
				{
					CompositionTarget.clear();
				}
				// 変換キーをアプリのショートカットや入力欄の確定処理に渡さない。
				if (CompositionTarget == Object &&
				    (Event->type() == QEvent::ShortcutOverride || Event->type() == QEvent::KeyPress))
				{
					const int Key = static_cast<QKeyEvent*>(Event)->key();
					if (Key == Qt::Key_Space || Key == Qt::Key_Return || Key == Qt::Key_Enter || Key == Qt::Key_Escape)
					{
						Event->accept();
						return true;
					}
				}
				if (PendingLanguage && !CompositionTarget && (Event->type() == QEvent::InputMethod ||
				    Event->type() == QEvent::FocusOut || Event->type() == QEvent::MouseButtonRelease))
				{
					QTimer::singleShot(0, this, &FEditor::ApplyLanguage);
				}
				return QMainWindow::eventFilter(Object, Event);
			}

			void closeEvent(QCloseEvent* Event) override
			{
				if (!CanLeave())
				{
					Event->ignore();
					return;
				}
				EndConnections();
				// 開始画面だけで終了した場合は、前回の作業配置を保持する。
				if (Session)
				{
					QSettings().setValue("WorkspaceLayout", saveState());
				}
			}

		private:
			struct FCaption
			{
				QObject* Object;
				QString Key;
				const char* Property;
			};

			// 登録対象はウィンドウと同じ寿命の部品だけ。作品から生成する行は含めない。
			template<typename T>
			T* BindText(T* Object, const QString& Key, const char* Property = "text")
			{
				Captions.append(FCaption{Object, Key, Property});
				Object->setProperty(Property, CaptionText(Object, Key));
				return Object;
			}

			QString CaptionText(QObject* Object, const QString& Key) const
			{
				// ドック見出しとウィンドウメニューでアクセスキー記号を二重化する。
				return qobject_cast<QDockWidget*>(Object) ? Strings.Text(Key).replace("&", "&&") : Strings.Text(Key);
			}

			QString CurrentApi;
			QLabel* ApiLabel = nullptr;

			void UpdateApiLabel()
			{
				if (!ApiLabel)
				{
					return;
				}
				const QVariant StatusValue = Canvas->property("RenderStatus");
				QString Reason;
				if (StatusValue.isValid())
				{
					switch (static_cast<Rendering::EPreviewResult>(StatusValue.toInt()))
					{
						case Rendering::EPreviewResult::Device: Reason = Strings.Text("ApiDevice"); break;
						case Rendering::EPreviewResult::Surface: Reason = Strings.Text("ApiSurface"); break;
						case Rendering::EPreviewResult::Shader: Reason = Strings.Text("ApiShader"); break;
						case Rendering::EPreviewResult::Resource: Reason = Strings.Text("ApiResource"); break;
						case Rendering::EPreviewResult::Ready: break;
					}
				}
				ApiLabel->setText(Reason.isEmpty() ? CurrentApi : Strings.Text("ApiError").arg(CurrentApi, Reason));
				const QString Adapter = Canvas->property("GpuAdapter").toString();
				ApiLabel->setToolTip(Reason.isEmpty() ? Adapter : Strings.Text("ApiRestart"));
			}

			void ApplyLanguage()
			{
				if (!PendingLanguage || CompositionTarget || QApplication::mouseButtons() != Qt::NoButton)
				{
					return;
				}
				Strings.Select(*PendingLanguage);
				Workspace->setItemText(0, Strings.Text("Standard"));
				Workspace->setItemText(1, Strings.Text("Animation"));
				Workspace->setItemText(2, Strings.Text("Nodes"));
				UpdateApiLabel();
				PendingLanguage.reset();
				for (const FCaption& Entry : Captions)
				{
					Entry.Object->setProperty(Entry.Property, CaptionText(Entry.Object, Entry.Key));
				}
				UpdatePlay();
				if (Session)
				{
					UpdateLabels();
					Inspect();
				}
				AssetKind->setItemText(0, Strings.Text("AllAssets"));
				AssetKind->setItemText(1, Strings.Text("Image"));
				AssetKind->setItemText(2, Strings.Text("Mesh"));
				FilterPresets();
				Canvas->SetErrorText(Strings.Text("PreviewError"));
				if (!StatusKey.isEmpty() && !statusBar()->currentMessage().isEmpty())
				{
					statusBar()->showMessage(Strings.Text(StatusKey), 3000);
				}
			}

			void Status(const QString& Key)
			{
				StatusKey = Key;
				statusBar()->showMessage(Strings.Text(Key), 4000);
			}

			const FEffectDocument& Document() const
			{
				return Session->Document();
			}

			QWidget* Panel(const QString& PanelName, Qt::DockWidgetArea Area, int Width)
			{
				QDockWidget* Dock = BindText(new QDockWidget(this), PanelName, "windowTitle");
				Dock->setObjectName(PanelName);
				QWidget* Body = new QWidget;
				Body->setMinimumWidth(Width);
				Dock->setWidget(Body);
				addDockWidget(Area, Dock);
				ProjectDocks.append(Dock);
				View->addAction(Dock->toggleViewAction());
				return Body;
			}

			void BuildProject()
			{
				QVBoxLayout* Project = new QVBoxLayout(Panel("Project", Qt::LeftDockWidgetArea, 220));
				Info->setTextFormat(Qt::PlainText);
				Info->setObjectName("ProjectName");
				Info->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				Project->addWidget(Info);
				Project->addWidget(Metadata);
				QHBoxLayout* Files = new QHBoxLayout;
				QPushButton* Load = BindText(new QPushButton, "Open");
				QPushButton* Write = BindText(new QPushButton, "Save");
				Files->addWidget(Load);
				Files->addWidget(Write);
				Project->addLayout(Files);
				connect(Load, &QPushButton::clicked, this, &FEditor::Open);
				connect(Write, &QPushButton::clicked, this, [this]() { Save(false); });
				QHBoxLayout* Filters = new QHBoxLayout;
				AssetSearch->setObjectName("AssetSearch");
				AssetKind->setObjectName("AssetKind");
				AssetKind->setSizeAdjustPolicy(QComboBox::AdjustToContents);
				AssetKind->addItems({Strings.Text("AllAssets"), Strings.Text("Image"), Strings.Text("Mesh")});
				Filters->addWidget(BindText(AssetSearch, "AssetSearch", "placeholderText"), 1);
				Filters->addWidget(AssetKind);
				Project->addLayout(Filters);
				Assets->setObjectName("Assets");
				Assets->setDragDropMode(QAbstractItemView::DragOnly);
				Assets->setSupportedDragActions(Qt::CopyAction);
				Assets->setMinimumHeight(Assets->fontMetrics().height() * 3);
				Project->addWidget(BindText(Assets, "AssetDropHint", "toolTip"), 1);
				connect(AssetSearch, &QLineEdit::textChanged, this, &FEditor::FilterAssets);
				connect(AssetKind, &QComboBox::currentIndexChanged, this, &FEditor::FilterAssets);
				QVBoxLayout* Library = new QVBoxLayout(Panel("Library", Qt::LeftDockWidgetArea, 220));
				Search->setObjectName("PresetSearch");
				Library->addWidget(BindText(Search, "Search", "placeholderText"));
				connect(Search, &QLineEdit::textChanged, this, &FEditor::FilterPresets);
				QScrollArea* Scroll = new QScrollArea;
				Scroll->setFrameShape(QFrame::NoFrame);
				Scroll->setWidgetResizable(true);
				QWidget* Body = new QWidget;
				Scroll->setWidget(Body);
				QVBoxLayout* List = new QVBoxLayout(Body);
				List->setContentsMargins(0, 0, 0, 0);
				List->setSpacing(3);
				Library->addWidget(Scroll, 1);
				for (const FEffectLayer& Layer : Presets)
				{
					QPushButton* Add = new QPushButton;
					Add->setObjectName("Preset");
					const std::string& Id = Layer.LayerId.Value;
					BindText(Add, Id == "sparks" ? "Sparks" : Id == "ring" ? "Ring" : Id == "flash" ? "Flash" :
					    Id == "sector" ? "Sector" : Id == "arcs" ? "Arcs" : Id == "plane" ? "Plane" : Id == "line" ? "Line" :
					    Id == "sphere" ? "Sphere" : Id == "cylinder" ? "Cylinder" : Id == "cone" ? "Cone" : "Polyline");
					BindText(Add, Id == "sparks" ? "ParticleCategory" : "ShapeCategory", "toolTip");
					Add->setIcon(PresetIcon(Layer));
					Add->setIconSize(QSize(24, 24));
					PresetButtons.append(Add);
					List->addWidget(Add);
					connect(Add, &QPushButton::clicked, this, [this, &Layer]()
					{
						FEffectLayer Added = Layer;
						Added.EndTimeSeconds = std::min(Added.EndTimeSeconds, Document().DurationSeconds);
						ApplyCommand(FAdd{std::move(Added)});
					});
				}
				const auto Example = [&](ESpatialPreset Kind, const char* Caption)
				{
					QPushButton* Add = BindText(new QPushButton, Caption);
					Add->setObjectName("SpatialPreset");
					BindText(Add, "SpatialCategory", "toolTip");
					PresetButtons.append(Add);
					List->addWidget(Add);
					connect(Add, &QPushButton::clicked, this, [this, Kind]()
					{
						std::vector<FCommand> Commands;
						for (FEffectLayer& Layer : SpatialPreset(Kind, Document().DurationSeconds))
						{
							Commands.emplace_back(FAdd{std::move(Layer)});
						}
						const FEditResult Result = Session->Edit(Commands);
						Finish(Result);
						if (Result && Session->Scope().Selection.size() > 1)
						{
							Rows->setCurrentCell(Rows->currentRow(), 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
						}
					});
				};
				Example(ESpatialPreset::Slash, "Slash");
				Example(ESpatialPreset::Projectile, "Projectile");
				Example(ESpatialPreset::Beam, "Beam");
				Example(ESpatialPreset::Aura, "Aura");
				const auto Change = [&](QPushButton* Button, const char* Name, bool bMotion, std::array<double, 3> Values)
				{
					Button->setObjectName(Name);
					PresetButtons.append(Button);
					List->addWidget(Button);
					connect(Button, &QPushButton::clicked, this, [this, Button, bMotion, Values]()
					{
						PreviewPreset(Button->text(), bMotion, Values);
					});
				};
				Change(BindText(new QPushButton, "RiseMotion"), "RiseMotion", true, {0., 3., 0.});
				Change(BindText(new QPushButton, "FallMotion"), "FallMotion", true, {0., -9.8, 0.});
				Change(BindText(new QPushButton, "IcePalette"), "IcePalette", false, {.12, .65, 1.});
				Change(BindText(new QPushButton, "EmberPalette"), "EmberPalette", false, {1., .18, .04});
				QPushButton* MeshButton = BindText(new QPushButton, "ImportMesh");
				MeshButton->setObjectName("ImportMesh");
				List->addWidget(MeshButton);
				connect(MeshButton, &QPushButton::clicked, this, &FEditor::ImportMesh);
				QPushButton* Reload = BindText(new QPushButton, "ReloadAssets");
				Reload->setObjectName("ReloadAssets");
				List->addWidget(Reload);
				connect(Reload, &QPushButton::clicked, this, [this]()
				{
					Stop();
					LoadAssets();
					Refresh();
				});
				List->addStretch();
				Library->addWidget(BindText(new QLabel, "PresetHint"));
			}

			void FilterAssets()
			{
				const int Kind = AssetKind->currentIndex();
				for (int Index = 0; Index < Assets->count(); ++Index)
				{
					QListWidgetItem* Item = Assets->item(Index);
					Item->setHidden((Kind && Item->data(Qt::UserRole + 1).toInt() != Kind) ||
					    !Item->text().contains(AssetSearch->text(), Qt::CaseInsensitive));
				}
			}

			void RefreshAssets()
			{
				// 取込・Undo・Redo は末尾に追加・削除する。作品の切替時は LoadAssets で一覧を消す。
				if (static_cast<std::size_t>(Assets->count()) == Document().Assets.size())
				{
					return;
				}
				Assets->clear();
				for (const FEffectAsset& Asset : Document().Assets)
				{
					QListWidgetItem* Item = new QListWidgetItem(QString::fromStdString(Asset.Name), Assets);
					Item->setData(Qt::UserRole, QString::fromStdString(Asset.AssetId.Value));
					Item->setData(Qt::UserRole + 1, Asset.Kind == EAssetKind::Image ? 1 : 2);
					Item->setToolTip(QString::fromStdString(Asset.Name + "\n" + Asset.RelativePath).toHtmlEscaped());
				}
				FilterAssets();
			}

			void FilterPresets()
			{
				for (QPushButton* Button : PresetButtons)
				{
					Button->setVisible(Button->text().contains(Search->text(), Qt::CaseInsensitive) ||
					                   Button->toolTip().contains(Search->text(), Qt::CaseInsensitive));
				}
			}

			void PreviewPreset(const QString& Caption, bool bMotion, const std::array<double, 3>& Values)
			{
				const FScope Scope = Session->Scope();
				if (Scope.Selection.empty())
				{
					Status("SelectForPreset");
					return;
				}
				const std::array<const char*, 3> Acceleration{"motion.acceleration.x", "motion.acceleration.y", "motion.acceleration.z"};
				const std::array<const char*, 3> Color{"surface.color.r", "surface.color.g", "surface.color.b"};
				const std::array<const char*, 3> Axes{"AccelerationX", "AccelerationY", "AccelerationZ"};
				const std::array<const char*, 3> Channels{"Red", "Green", "Blue"};
				std::vector<FCommand> Commands;
				QStringList Differences;
				for (const FLayerId& Id : Scope.Selection)
				{
					const FEffectLayer& Layer = *std::ranges::find(Document().Layers, Id, &FEffectLayer::LayerId);
					if (bMotion && std::holds_alternative<FRibbonShape>(Layer.Shape))
					{
						Status("RibbonMotion");
						return;
					}
					const std::vector<FProperty> Items = Properties(Layer, Scope);
					for (std::size_t Index = 0; Index < Values.size(); ++Index)
					{
						const auto Field = std::ranges::find(Items, (bMotion ? Acceleration : Color)[Index], &FProperty::Id);
						// 同値の成分も含めて全対象の保護を先に確認する。
						if (Field == Items.end() || !Field->bEditable || Field->bKeyed)
						{
							Status("ProtectedPreset");
							return;
						}
						const double Before = std::get<double>(Field->Value);
						if (Before != Values[Index])
						{
							Commands.emplace_back(FSet{Id, Field->Id, std::string(Field->Unit), Values[Index]});
							const QString Label = Strings.Text((bMotion ? Axes : Channels)[Index]);
							Differences << QString("%1 [%2]   %3   %4 → %5").arg(QString::fromStdString(Layer.Name),
							    QString::fromStdString(Id.Value), Label, QString::number(Before, 'g', QLocale::FloatingPointShortest),
							    QString::number(Values[Index]));
						}
					}
				}
				if (Commands.empty())
				{
					Status("SamePreset");
					return;
				}
				Stop();
				if (!Session->BeginDrag())
				{
					Status("EditError");
					return;
				}
				if (!Session->UpdateDrag(Commands))
				{
					Session->CancelDrag();
					Status("EditError");
					return;
				}
				// ノード表示では合成結果が隠れるため、差分の確認中だけ標準表示にする。
				const bool bFromNodes = Workspace->currentIndex() == 2;
				if (bFromNodes)
				{
					Workspace->setCurrentIndex(0);
				}
				ShowDocument();
				QDialog Dialog(this);
				Dialog.setWindowTitle(Caption);
				QVBoxLayout Layout(&Dialog);
				QPlainTextEdit Changes;
				Changes.setReadOnly(true);
				Changes.setPlainText(Differences.join('\n'));
				Layout.addWidget(&Changes);
				QDialogButtonBox Buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
				Buttons.button(QDialogButtonBox::Ok)->setText(Strings.Text("Accept"));
				Buttons.button(QDialogButtonBox::Cancel)->setText(Strings.Text("Cancel"));
				Layout.addWidget(&Buttons);
				connect(&Buttons, &QDialogButtonBox::accepted, &Dialog, &QDialog::accept);
				connect(&Buttons, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
				// 合成結果を見ながら差分を確認できるよう、左パネル側に配置する。
				Dialog.move(mapToGlobal(QPoint(0, height() / 3)));
				if (Dialog.exec() == QDialog::Accepted)
				{
					Finish(Session->CommitDrag());
				}
				else
				{
					Session->CancelDrag();
					ShowDocument();
				}
				if (bFromNodes)
				{
					Workspace->setCurrentIndex(2);
				}
			}

			void ChangeEmission(int Index)
			{
				Stop();
				const FEffectLayer& Layer = *std::ranges::find(Document().Layers, Target(), &FEffectLayer::LayerId);
				if (Index == static_cast<int>(Layer.Emission.index()))
				{
					return;
				}
				FEmission Next = FSingleEmission{};
				const auto Copy = [&](auto& Emit)
				{
					std::visit([&](const auto& Current)
					{
						if constexpr (requires { Current.Region; })
						{
							Emit.Region = Current.Region;
							Emit.LifeSeconds = Current.LifeSeconds;
							Emit.SpeedMetersPerSecond = Current.SpeedMetersPerSecond;
							Emit.Direction = Current.Direction;
							Emit.Space = Current.Space;
						}
					}, Layer.Emission);
				};
				if (Index == 1)
				{
					FBurstEmission Burst{24, FPointRegion{}, {.5, 1}, {1, 2}};
					Copy(Burst);
					Next = Burst;
				}
				else if (Index == 2)
				{
					FRateEmission Rate{24, FPointRegion{}, {.5, 1}, {1, 2}, EDirection::Up};
					Copy(Rate);
					Next = Rate;
				}
				if (!std::holds_alternative<FSingleEmission>(Layer.Emission))
				{
					QMessageBox Dialog(QMessageBox::Question, Strings.Text("Emission"),
					    Strings.Text(Index == 0 ? "DropEmission" : "DropCount"), QMessageBox::Ok | QMessageBox::Cancel, this);
					Dialog.button(QMessageBox::Ok)->setText(Strings.Text("Accept"));
					Dialog.button(QMessageBox::Cancel)->setText(Strings.Text("Cancel"));
					if (Dialog.exec() != QMessageBox::Ok)
					{
						Inspect();
						return;
					}
				}
				ApplyCommand(FReplaceEmission{Target(), Next});
			}

			void EditPoints()
			{
				Stop();
				const FEffectLayer& Layer = *std::ranges::find(Document().Layers, Target(), &FEffectLayer::LayerId);
				const FRibbonPath& Path = std::get<FRibbonPath>(std::get<FRibbonShape>(Layer.Shape).Source);
				QDialog Dialog(this);
				Dialog.setWindowTitle(Strings.Text("EditPoints"));
				QVBoxLayout Layout(&Dialog);
				QTableWidget Table(0, 3);
				Table.setHorizontalHeaderLabels({"X (m)", "Y (m)", "Z (m)"});
				Layout.addWidget(&Table);
				const auto Insert = [&](int Row, const std::array<double, 3>& Point)
				{
					Table.insertRow(Row);
					for (int I = 0; I < 3; ++I)
					{
						Table.setItem(Row, I, new QTableWidgetItem(QString::number(Point[I], 'g', 17)));
					}
				};
				for (const std::array<double, 3>& Point : Path.Points)
				{
					Insert(Table.rowCount(), Point);
				}
				QDialogButtonBox Buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
				Buttons.button(QDialogButtonBox::Ok)->setText(Strings.Text("Accept"));
				Buttons.button(QDialogButtonBox::Cancel)->setText(Strings.Text("Cancel"));
				connect(Buttons.addButton(Strings.Text("InsertPoint"), QDialogButtonBox::ActionRole),
				    &QPushButton::clicked, &Dialog, [&]()
				{
					const int Row = Table.currentRow() < 0 ? Table.rowCount() : Table.currentRow() + 1;
					Insert(Row, {});
					Table.setCurrentCell(Row, 0);
				});
				connect(Buttons.addButton(Strings.Text("DeletePoint"), QDialogButtonBox::ActionRole),
				    &QPushButton::clicked, &Dialog, [&]() { Table.removeRow(Table.currentRow()); });
				Layout.addWidget(&Buttons);
				QLabel Error;
				Layout.addWidget(&Error);
				connect(&Buttons, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
				connect(&Buttons, &QDialogButtonBox::accepted, &Dialog, [&]()
				{
					std::vector<std::array<double, 3>> Values;
					for (int Row = 0; Row < Table.rowCount(); ++Row)
					{
						std::array<double, 3>& Point = Values.emplace_back();
						for (int I = 0; I < 3; ++I)
						{
							bool bValid = false;
							Point[I] = Table.item(Row, I)->text().toDouble(&bValid);
							if (!bValid || !std::isfinite(Point[I]))
							{
								Error.setText(Strings.Text("InvalidPoints"));
								Table.setCurrentCell(Row, I);
								return;
							}
						}
					}
					if (Values.size() < 2)
					{
						Error.setText(Strings.Text("InvalidPoints"));
						return;
					}
					ApplyCommand(FSet{Target(), "shape.source.points", "m", std::move(Values)});
					Dialog.accept();
				});
				Dialog.exec();
			}

			void BuildDetails(QFormLayout* Form)
			{
				Details = Form;
				QHBoxLayout* Tools = new QHBoxLayout;
				QPushButton* Nodes = BindText(new QPushButton, "Nodes");
				Nodes->setObjectName("Nodes");
				Curve->setObjectName("Curve");
				Attribute->setObjectName("Attribute");
				Attribute->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
				Tools->addWidget(Attribute, 1);
				Tools->addWidget(BindText(Curve, "Curve"));
				Tools->addWidget(Nodes);
				Form->addRow(Tools);
				connect(Nodes, &QPushButton::clicked, this, [this]()
				{
					Workspace->setCurrentIndex(Workspace->currentIndex() == 2 ? 0 : 2);
				});
				connect(Attribute, &QComboBox::currentIndexChanged, this, [this](int Index)
				{
					if (Index >= 0)
					{
						Curve->setEnabled(Attribute->itemData(Index, Qt::UserRole + 1).toBool());
						UpdateWorkspace();
					}
				});
				connect(Curve, &QPushButton::clicked, this, [this]()
				{
					Stop();
					const FEffectLayer& Layer = *std::ranges::find(Document().Layers, Target(), &FEffectLayer::LayerId);
					const std::vector<FProperty> Items = Properties(Layer, Session->Scope());
					const std::string Id = Attribute->currentData().toString().toStdString();
					const auto Found = std::ranges::find(Items, Id, &FProperty::Id);
					if (Found != Items.end() && Found->bEditable)
					{
						const std::optional<FCommand> Command = EditCurve(this, Strings, Layer, *Found,
						    Attribute->currentText(), PositionSeconds, Document().DurationSeconds);
						if (Command)
						{
							ApplyCommand(*Command);
						}
					}
				});
				Form->addRow(BindText(new QLabel, "BaseValues"));
				const auto Number = [&](const char* Id, const char* Caption)
				{
					QDoubleSpinBox* Field = new QDoubleSpinBox;
					Field->setObjectName(Id);
					Field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
					Field->setKeyboardTracking(false);
					Field->setSingleStep(.01);
					QLabel* Label = BindText(new QLabel, Caption);
					Form->addRow(Label, Field);
					Numbers.push_back({Id, Field, Label});
					connect(Field, &QDoubleSpinBox::valueChanged, this, [this, Field, Id](double Value)
					{
						const std::string Unit = Field->property("Unit").toString().toStdString();
						const FValue Input = Value == 0 && std::string_view(Id) == "period" ? FValue{} :
						    Unit == "count" ? FValue{static_cast<std::uint32_t>(Value)} : FValue{Value};
						ApplyCommand(FSet{Target(), Id, Unit, Input});
					});
				};
				Number("start", "StartTime");
				Number("end", "EndTime");
				Number("period", "Period");
				const auto ChoiceRow = [&](const char* Id, const char* Caption)
				{
					QComboBox* Box = new QComboBox;
					Box->setObjectName(Id);
					Box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
					Form->addRow(BindText(new QLabel, Caption), Box);
					Choices.push_back(Box);
					connect(Box, &QComboBox::activated, this, [this, Box, Id](int Index)
					{
						const QVariant Data = Box->itemData(Index);
						const FValue Value = Data.isValid() ? FValue{Data.toString().toStdString()} : FValue{};
						ApplyCommand(FSet{Target(), Id, Box->property("Unit").toString().toStdString(), Value});
					});
				};
				ChoiceRow("parent", "ParentLayer");
				EmissionMode->setObjectName("emit.mode");
				Form->addRow(BindText(new QLabel, "Emission"), EmissionMode);
				connect(EmissionMode, &QComboBox::activated, this, &FEditor::ChangeEmission);
				Number("emit.rate", "ParticleRate");
				ChoiceRow("emit.space", "ParticleSpace");
				ChoiceRow("emit.direction", "ParticleDirection");
				Number("transform.position.x", "PositionX");
				Number("transform.position.y", "PositionY");
				Number("transform.position.z", "PositionZ");
				Number("transform.rotation.x", "RotationX");
				Number("transform.rotation.y", "RotationY");
				Number("transform.rotation.z", "RotationZ");
				Number("motion.spin.x", "SpinX");
				Number("motion.spin.y", "SpinY");
				Number("motion.spin.z", "Spin");
				Number("motion.acceleration.x", "AccelerationX");
				Number("motion.acceleration.y", "AccelerationY");
				Number("motion.acceleration.z", "AccelerationZ");
				Number("shape.radius", "Radius");
				Number("shape.width", "Stroke");
				Number("shape.angle", "Angle");
				Number("shape.trim.start", "TrimStart");
				Number("shape.trim.end", "TrimEnd");
				Number("shape.copies", "Copies");
				ChoiceRow("shape.source.start", "BeamStart");
				ChoiceRow("shape.source.end", "BeamEnd");
				Number("shape.source.jitter", "Jitter");
				ChoiceRow("shape.source.target", "TrailTarget");
				ChoiceRow("shape.source.limit", "TrailLimit");
				Number("shape.source.amount", "TrailAmount");
				Form->addRow(BindText(PathButton, "EditPoints"));
				connect(PathButton, &QPushButton::clicked, this, &FEditor::EditPoints);
				Number("shape.source.trim.start", "TrimStart");
				Number("shape.source.trim.end", "TrimEnd");
				Number("shape.fade", "RibbonFade");
				ChoiceRow("shape.uv", "RibbonUV");
				Number("surface.uvSpeed.x", "SpeedU");
				Number("surface.uvSpeed.y", "SpeedV");
				Number("surface.uvSpin", "SpinUV");
				Number("shape.stretch", "Stretch");
				Number("emit.life.min", "LifeMin");
				Number("emit.life.max", "LifeMax");
				Number("emit.speed.min", "SpeedMin");
				Number("emit.speed.max", "SpeedMax");
				Number("surface.opacity", "Opacity");
				Form->addRow(BindText(new QLabel, "Facing"), Facing);
				Form->addRow(BindText(new QLabel, "Blend"), Blend);
				Facing->setObjectName("Facing");
				Blend->setObjectName("Blend");
				connect(Facing, &QComboBox::activated, this, [this](int Index)
				{
					ApplyCommand(FSet{Target(), "shape.facing", "facing", static_cast<EFacing>(Index)});
				});
				connect(Blend, &QComboBox::activated, this, [this](int Index)
				{
					ApplyCommand(FSet{Target(), "surface.blend", "blend", static_cast<EBlendMode>(Index)});
				});
				const auto AssetRow = [&](QComboBox* Box, const char* Name, const char* Key)
				{
					Box->setObjectName(Name);
					Box->setAcceptDrops(true);
					Box->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
					Form->addRow(BindText(new QLabel, Key), Box);
					connect(Box, &QComboBox::activated, this, [this, Box](int Index)
					{
						const std::string Id = Box->itemData(Index).toString().toStdString();
						if (!Id.empty() && !CanUseAsset(*Session, *Canvas, {Id}))
						{
							Status("InvalidAssets");
							Inspect();
							return;
						}
						const FEffectSurface& Surface = SelectedLayer().Surface;
						if (Box == Noise && (Id.empty() || !Surface.Dissolve))
						{
							std::optional<FDissolveSettings> Next;
							if (!Id.empty())
							{
								Next = FDissolveSettings{{Id}, .5, .05, {1, .5, .1}};
							}
							ApplyCommand(FSurfaceOptions{Target(), Surface.Sheet, Next});
							return;
						}
						const char* Property = Box == Noise ? "surface.dissolve.noise" : Box == Mask ? "surface.mask" :
						                       Box == Mesh ? "shape.asset" : "surface.image";
						ApplyCommand(FSet{Target(), Property, "assetId", Id.empty() ? FValue{} : FValue{Id}});
					});
				};
				AssetRow(Mesh, "Mesh", "Mesh");
				AssetRow(Image, "Image", "Image");
				Import->setObjectName("Import");
				Form->addRow(BindText(Import, "Import"));
				connect(Import, &QPushButton::clicked, this, [this]() { ImportImage(EImageSlot::Image); });
				Sheet->setObjectName("Sheet");
				Form->addRow(BindText(Sheet, "Sheet"));
				connect(Sheet, &QCheckBox::clicked, this, [this](bool bOn)
				{
					const FEffectSurface& Surface = SelectedLayer().Surface;
					std::optional<FSpriteSheet> Next;
					if (bOn)
					{
						Next = FSpriteSheet{1, 1, 0, 1, 12, true};
					}
					ApplyCommand(FSurfaceOptions{Target(), Next, Surface.Dissolve});
				});
				Number("surface.sheet.columns", "SheetColumns");
				Number("surface.sheet.rows", "SheetRows");
				Number("surface.sheet.start", "SheetStart");
				Number("surface.sheet.count", "SheetCount");
				Number("surface.sheet.fps", "SheetSpeed");
				LoopSheet->setObjectName("LoopSheet");
				Form->addRow(BindText(LoopSheet, "LoopSheet"));
				connect(LoopSheet, &QCheckBox::clicked, this, [this](bool bOn)
				{
					ApplyCommand(FSet{Target(), "surface.sheet.loop", "bool", bOn});
				});
				AssetRow(Mask, "Mask", "Mask");
				Form->addRow(BindText(ImportMask, "ImportMask"));
				connect(ImportMask, &QPushButton::clicked, this, [this]() { ImportImage(EImageSlot::Mask); });
				AssetRow(Noise, "Noise", "Noise");
				Form->addRow(BindText(ImportNoise, "ImportNoise"));
				connect(ImportNoise, &QPushButton::clicked, this, [this]() { ImportImage(EImageSlot::Noise); });
				Number("surface.dissolve.threshold", "Threshold");
				Number("surface.dissolve.edge", "EdgeWidth");
				Number("surface.dissolve.edgeColor.r", "EdgeRed");
				Number("surface.dissolve.edgeColor.g", "EdgeGreen");
				Number("surface.dissolve.edgeColor.b", "EdgeBlue");
			}

			const FEffectLayer& SelectedLayer() const
			{
				return *std::ranges::find(Document().Layers, Target(), &FEffectLayer::LayerId);
			}

			void InspectDetails(const FEffectLayer& Layer, bool bLocked)
			{
				const QSignalBlocker BlockAttribute(Attribute);
				const QString Previous = Attribute->currentData().toString();
				Attribute->clear();
				const auto AddTrack = [&](const char* Id, const QString& Caption)
				{
					const bool bKeys = std::ranges::contains(Layer.Tracks, Id, &FEffectTrack::PropertyId);
					Attribute->addItem((bKeys ? "◆ " : "") + Caption, QString(Id));
					const bool bEditable = !bLocked && !std::ranges::contains(Session->Scope().Locks, FLock{Layer.LayerId, Id});
					Attribute->setItemData(Attribute->count() - 1, bEditable, Qt::UserRole + 1);
				};
				AddTrack("surface.opacity", Strings.Text("Opacity"));
				AddTrack("surface.emission", Strings.Text("Intensity"));
				AddTrack("surface.color.r", Strings.Text("Red"));
				AddTrack("surface.color.g", Strings.Text("Green"));
				AddTrack("surface.color.b", Strings.Text("Blue"));
				AddTrack("transform.scale.x", Strings.Text("ScaleX"));
				AddTrack("transform.scale.y", Strings.Text("ScaleY"));
				AddTrack("transform.scale.z", Strings.Text("ScaleZ"));
				const std::vector<FProperty> Items = Properties(Layer, Session->Scope());
				EmissionMode->clear();
				EmissionMode->addItems({Strings.Text("Single"), Strings.Text("Burst"), Strings.Text("Rate")});
				EmissionMode->setCurrentIndex(static_cast<int>(Layer.Emission.index()));
				EmissionMode->setEnabled(!bLocked);
				Details->setRowVisible(PathButton, std::ranges::contains(Items, "shape.source.points", &FProperty::Id));
				PathButton->setEnabled(!bLocked);
				for (QComboBox* Box : Choices)
				{
					const auto Found = std::ranges::find(Items, Box->objectName().toStdString(), &FProperty::Id);
					Details->setRowVisible(Box, Found != Items.end());
					Box->clear();
					if (Found == Items.end())
					{
						continue;
					}
					Box->setEnabled(Found->bEditable);
					Box->setProperty("Unit", QString::fromLatin1(Found->Unit.data(), Found->Unit.size()));
					if (Found->Unit == "layerId")
					{
						if (Found->bOptional)
						{
							Box->addItem(Strings.Text("None"));
						}
						int Row = 0;
						for (const FEffectLayer& Other : Document().Layers)
						{
							++Row;
							if (Other.LayerId != Layer.LayerId)
							{
								Box->addItem(QString::number(Row) + "  " + QString::fromStdString(Other.Name),
								             QString::fromStdString(Other.LayerId.Value));
							}
						}
					}
					else
					{
						for (const std::string_view Key : Found->Choices)
						{
							const QString Caption = Strings.Text(Key == "world" ? "World" : Key == "follow" ? "Follow" :
							    Key == "radial" ? "Radial" : Key == "up" ? "Upward" : Key == "stretch" ? "FitUV" :
							    Key == "repeat" ? "RepeatUV" : Key == "seconds" ? "TrailTime" : "TrailDistance");
							Box->addItem(Caption, QString::fromLatin1(Key.data(), Key.size()));
						}
					}
					if (const std::string* Value = std::get_if<std::string>(&Found->Value))
					{
						Box->setCurrentIndex(Box->findData(QString::fromStdString(*Value)));
					}
				}
				for (const FNumber& Row : Numbers)
				{
					const auto Found = std::ranges::find(Items, Row.Id, &FProperty::Id);
					const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape);
					const bool bVisible = Found != Items.end() &&
					    !(Arc && Arc->Kind != EArcKind::Ring && Found->Id == "shape.width");
					Details->setRowVisible(Row.Field, bVisible);
					if (!bVisible)
					{
						continue;
					}
					const FProperty& Item = *Found;
					const QSignalBlocker Block(Row.Field);
					const bool bInteger = Item.Type == EValueType::Integer;
					Row.Field->setProperty("Unit", QString::fromUtf8(Item.Unit.data(), static_cast<qsizetype>(Item.Unit.size())));
					Row.Field->setDecimals(bInteger ? 0 : 6);
					Row.Field->setSingleStep(bInteger || Item.Unit == "deg" || Item.Unit == "deg/s" ? 1. : .01);
					Row.Field->setRange(Item.Minimum.value_or(-std::numeric_limits<double>::max()),
					                    Item.Maximum.value_or(std::numeric_limits<double>::max()));
					if (Item.Id == "shape.source.amount")
					{
						Row.Field->setSuffix(Item.Unit == "s" ? " s" : " m");
					}
					if (Item.Id == "period")
					{
						Row.Field->setSpecialValueText(Strings.Text("None"));
					}
					Row.Field->setValue(std::holds_alternative<std::monostate>(Item.Value) ? 0 :
					    bInteger ? std::get<std::uint32_t>(Item.Value) : std::get<double>(Item.Value));
					Row.Field->setEnabled(Item.bEditable);
					if (Item.Id.starts_with("transform.") || Item.Id == "shape.radius" || Item.Id == "shape.width" ||
					    Item.Id == "shape.angle" || Item.Id == "surface.dissolve.threshold" || Item.Id.starts_with("shape.trim.") || Item.Id.starts_with("shape.source.trim."))
					{
						AddTrack(Row.Id, Row.Label->text());
					}
				}
				Attribute->setCurrentIndex(std::max(0, Attribute->findData(Previous)));
				Curve->setEnabled(Attribute->currentData(Qt::UserRole + 1).toBool());
				const FPlaneShape* Plane = std::get_if<FPlaneShape>(&Layer.Shape);
				Details->setRowVisible(Facing, Plane != nullptr);
				Facing->clear();
				Facing->addItems({Strings.Text("Camera"), Strings.Text("Fixed"), Strings.Text("Velocity")});
				Facing->setCurrentIndex(Plane ? static_cast<int>(Plane->Facing) : 0);
				Blend->clear();
				Blend->addItems({Strings.Text("Alpha"), Strings.Text("Additive")});
				Blend->setCurrentIndex(static_cast<int>(Layer.Surface.Blend));
				Facing->setEnabled(!bLocked);
				Blend->setEnabled(!bLocked);
				Import->setEnabled(!bLocked);
				ImportMask->setEnabled(!bLocked);
				ImportNoise->setEnabled(!bLocked);
				const FEffectSurface& Surface = Layer.Surface;
				Sheet->setEnabled(!bLocked && Surface.ImageId.has_value());
				Sheet->setChecked(Surface.Sheet.has_value());
				Details->setRowVisible(LoopSheet, Sheet->isChecked());
				LoopSheet->setEnabled(!bLocked);
				LoopSheet->setChecked(Surface.Sheet && Surface.Sheet->bLoop);
				const FMeshShape* Shape = std::get_if<FMeshShape>(&Layer.Shape);
				Details->setRowVisible(Mesh, Shape != nullptr);
				const auto Fill = [&](QComboBox* Box, const std::optional<FAssetId>& Id)
				{
					Box->setEnabled(!bLocked);
					Box->clear();
					if (Box != Mesh)
					{
						Box->addItem(Strings.Text("None"));
					}
					for (const FEffectAsset& Asset : Document().Assets)
					{
						if ((Box == Mesh) != (Asset.Kind == EAssetKind::Mesh))
						{
							continue;
						}
						const QString Label = QString::fromStdString(Asset.Name);
						Box->addItem(Canvas->HasAsset(Asset.AssetId) ? Label : "⚠ " + Label, QString::fromStdString(Asset.AssetId.Value));
						Box->setItemData(Box->count() - 1, QString::fromStdString(Asset.RelativePath), Qt::ToolTipRole);
						if (Id == Asset.AssetId)
						{
							Box->setCurrentIndex(Box->count() - 1);
						}
					}
				};
				Fill(Image, Surface.ImageId);
				Fill(Mask, Surface.MaskId);
				Fill(Noise, Surface.Dissolve ? Surface.Dissolve->NoiseId : FAssetId{});
				if (Shape)
				{
					Fill(Mesh, Shape->AssetId);
				}
			}

			void ImportImage(EImageSlot Slot)
			{
				Stop();
				const QString Path = QFileDialog::getOpenFileName(this, Strings.Text("Import"), {}, "PNG (*.png)");
				if (Path.isEmpty())
				{
					return;
				}
				QImageReader Reader(Path, "png");
				Reader.setAutoDetectImageFormat(false);
				const QImage Source = Reader.read();
				if (Source.isNull())
				{
					Status("InvalidImage");
					return;
				}
				if (bNeedsPath && !Save(false))
				{
					return;
				}
				const std::string Id = "image-" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
				const FEffectAsset Asset{{Id}, QFileInfo(Path).fileName().toStdString(), EAssetKind::Image, "assets/" + Id + ".png"};
				const std::optional<FSpriteSheet>& Grid = SelectedLayer().Surface.Sheet;
				if (Slot == EImageSlot::Image && Grid && !Grid->CanDivide(std::uint32_t(Source.width()), std::uint32_t(Source.height())))
				{
					Status("InvalidSheet");
					return;
				}
				const FEditResult Result = Session->ImportImage(Asset, std::filesystem::path(Path.toStdWString()), Slot);
				if (Result)
				{
					Canvas->AddImage(Asset.AssetId, Source);
					Refresh();
				}
				else
				{
					Status("Asset");
				}
			}

			void ImportMesh()
			{
				Stop();
				const QString Path = QFileDialog::getOpenFileName(this, Strings.Text("ImportMesh"), {}, "OBJ (*.obj)");
				if (Path.isEmpty())
				{
					return;
				}
				FMeshVertices Vertices = ReadMesh(Path);
				if (Vertices.empty())
				{
					Status("InvalidMesh");
					return;
				}
				if (bNeedsPath && !Save(false))
				{
					return;
				}
				const std::string Id = "mesh-" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
				const FEffectAsset Asset{{Id}, QFileInfo(Path).fileName().toStdString(), EAssetKind::Mesh, "assets/" + Id + ".obj"};
				FEffectLayer Layer = Presets[5];
				Layer.Name = Asset.Name;
				Layer.EndTimeSeconds = Document().DurationSeconds;
				const FEditResult Result = Session->ImportMesh(Asset, std::filesystem::path(Path.toStdWString()), std::move(Layer));
				if (Result)
				{
					Canvas->AddMesh(Asset.AssetId, std::move(Vertices));
					Refresh();
				}
				else
				{
					Status("Asset");
				}
			}

			void LoadAssets()
			{
				Assets->DragPrefix = QUuid::createUuid().toRfc4122();
				Assets->clear();
				Canvas->ClearAssets();
				const std::expected<std::vector<FMissingAsset>, FDocumentError> Missing = Session->InspectAssets();
				if (!Missing)
				{
					ShowFailure(this, Strings, Missing.error());
					return;
				}
				QStringList Invalid;
				for (const FEffectAsset& Asset : Document().Assets)
				{
					const QString Path = QString::fromStdWString((Session->FilePath().parent_path() / Asset.RelativePath).wstring());
					if (!std::ranges::contains(*Missing, Asset.AssetId, &FMissingAsset::AssetId))
					{
						if (Asset.Kind == EAssetKind::Mesh)
						{
							FMeshVertices Vertices = ReadMesh(Path);
							if (!Vertices.empty())
							{
								Canvas->AddMesh(Asset.AssetId, std::move(Vertices));
							}
						}
						else
						{
							QImageReader Reader(Path, "png");
							Reader.setAutoDetectImageFormat(false);
							const QImage Source = Reader.read();
							if (!Source.isNull())
							{
								Canvas->AddImage(Asset.AssetId, Source);
							}
						}
					}
					const bool bMissing = !Canvas->HasAsset(Asset.AssetId);
					QStringList Users;
					for (const FEffectLayer& Layer : Document().Layers)
					{
						const FEffectSurface& Surface = Layer.Surface;
						const FMeshShape* Shape = std::get_if<FMeshShape>(&Layer.Shape);
						const bool bUsed = Surface.ImageId == Asset.AssetId || Surface.MaskId == Asset.AssetId ||
						    (Surface.Dissolve && Surface.Dissolve->NoiseId == Asset.AssetId) || (Shape && Shape->AssetId == Asset.AssetId);
						if ((bMissing && bUsed) || (Surface.ImageId == Asset.AssetId && Surface.Sheet &&
						    !Canvas->CanDivide(Asset.AssetId, *Surface.Sheet)))
						{
							Users.append(QString::fromStdString(Layer.Name));
						}
					}
					if (bMissing || !Users.isEmpty())
					{
						Invalid.append(QString::fromStdString(Asset.RelativePath) + "  " + Users.join(", "));
					}
				}
				if (!Invalid.isEmpty())
				{
					QMessageBox::warning(this, Strings.Text("ReloadAssets"), Strings.Text("InvalidAssets") + "\n" + Invalid.join("\n"));
				}
			}

			void BuildNodes()
			{
				QScrollArea* Scroll = new QScrollArea;
				Scroll->setObjectName("NodeOverview");
				Scroll->setWidgetResizable(true);
				Scroll->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
				QWidget* Body = new QWidget;
				QGridLayout* Grid = new QGridLayout(Body);
				NodeTitle->setTextFormat(Qt::PlainText);
				NodeTitle->setObjectName("NodeTitle");
				NodeTitle->setAlignment(Qt::AlignCenter);
				NodeTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				Grid->addWidget(NodeTitle, 0, 0, 1, 3);
				for (int Index = 0; Index < 4; ++Index)
				{
					QLabel* Card = new QLabel;
					Card->setTextFormat(Qt::PlainText);
					Card->setAlignment(Qt::AlignCenter);
					Card->setStyleSheet("background:#171b24;border-top:3px solid #61baff;padding:10px");
					// 時計 → 発生 → 更新 → 出力を狭い中央領域にも収める。
					Grid->addWidget(Card, Index < 2 ? 1 : 3, Index == 0 || Index == 3 ? 0 : 2);
					NodeCards[static_cast<std::size_t>(Index)] = Card;
				}
				Grid->addWidget(new QLabel("→"), 1, 1, Qt::AlignCenter);
				Grid->addWidget(new QLabel("↓"), 2, 2, Qt::AlignCenter);
				Grid->addWidget(new QLabel("←"), 3, 1, Qt::AlignCenter);
				Grid->setRowStretch(1, 1);
				Grid->setRowStretch(3, 1);
				Scroll->setWidget(Body);
				Pages->addWidget(Scroll);
			}

			void UpdateWorkspace()
			{
				if (Workspace->currentIndex() == 0)
				{
					return;
				}
				const FScope Scope = Session->Scope();
				const bool bSingle = Scope.Selection.size() == 1;
				if (Workspace->currentIndex() == 1)
				{
					AnimationEdit->setEnabled(bSingle && Curve->isEnabled());
					Chart->setVisible(bSingle);
					if (!bSingle)
					{
						AnimationTitle->setText(Strings.Text("SelectLayer"));
						AnimationTitle->setToolTip(QString());
						return;
					}
					const FEffectLayer& Layer = SelectedLayer();
					const std::string Id = Attribute->currentData().toString().toStdString();
					const std::vector<FProperty> Items = Properties(Layer, Scope);
					const auto Item = std::ranges::find(Items, Id, &FProperty::Id);
					const auto Track = std::ranges::find(Layer.Tracks, Id, &FEffectTrack::PropertyId);
					const FEffectTrack* Data = Track == Layer.Tracks.end() ? nullptr : &*Track;
					Chart->SetCurve(Data, std::get<double>(Item->Value), Document().DurationSeconds);
					Chart->Seek(PositionSeconds);
					const QString Axis = Data && Data->TimeAxis == ETimeAxis::LifeRatio ? Strings.Text("Life") : Strings.Text("Seconds");
					AnimationTitle->setText(Attribute->currentText() + "   /   " + Axis);
					AnimationTitle->setToolTip(AnimationTitle->text());
					return;
				}
				if (!bSingle)
				{
					NodeTitle->setText(Strings.Text("SelectLayer"));
					NodeTitle->setToolTip(QString());
					for (QLabel* Card : NodeCards)
					{
						Card->setText("—");
					}
					return;
				}
				const FEffectLayer& Layer = SelectedLayer();
				NodeTitle->setText(Strings.Text("Nodes") + " · " + QString::fromStdString(Layer.Name));
				NodeTitle->setToolTip(NodeTitle->text().toHtmlEscaped());
				const FBurstEmission* Burst = std::get_if<FBurstEmission>(&Layer.Emission);
				const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape);
				const FLineShape* Line = std::get_if<FLineShape>(&Layer.Shape);
				const FSolidShape* Solid = std::get_if<FSolidShape>(&Layer.Shape);
				const QString Shape = Solid ? Strings.Text(Solid->Kind == ESolidKind::Sphere ? "Sphere" :
				    Solid->Kind == ESolidKind::Cylinder ? "Cylinder" : "Cone") :
				    std::holds_alternative<FMeshShape>(Layer.Shape) ? Strings.Text("Mesh") : Arc ? Strings.Text(Arc->Kind == EArcKind::Ring ? "Ring" :
				    Arc->Kind == EArcKind::Circle ? "Circle" : "Sector") :
				    Line ? Strings.Text(Line->Kind == ELineKind::Line ? "Line" : "Polyline") :
				    std::holds_alternative<FRibbonShape>(Layer.Shape) ? Strings.Text("Ribbon") : Strings.Text("Plane");
				const auto Node = [this](std::size_t Index, const QString& Header, const QString& Data)
				{
					NodeCards[Index]->setText(Header + "\n\n" + Data);
				};
				Node(0, Strings.Text("Clock"), QString("%1 – %2 s").arg(Layer.StartTimeSeconds).arg(Layer.EndTimeSeconds));
				Node(1, Strings.Text("Emission"), Burst ? Strings.Text("BurstInfo").arg(Burst->BurstCount)
				    .arg(Burst->LifeSeconds[0]).arg(Burst->LifeSeconds[1]) :
				    Strings.Text(std::holds_alternative<FSingleEmission>(Layer.Emission) ? "Single" : "Rate"));
				Node(2, Strings.Text("Update"), Strings.Text("TrackInfo").arg(Layer.Tracks.size()).arg(Layer.Motion.SpinDegreesPerSecond[2]));
				Node(3, Strings.Text("Output"), Shape + "\n" + Blend->currentText());
			}

			void MoveLayer(int Offset)
			{
				ApplyCommand(FMove{Target(), static_cast<std::size_t>(Rows->currentRow() + Offset)});
			}

			void ListPropertyLocks()
			{
				PropertyLocks->clear();
				const FScope Scope = Session->Scope();
				const FEffectLayer& Layer = SelectedLayer();
				for (const FProperty& Item : Properties(Layer, Scope))
				{
					const auto Field = Fields.find(Item.Id);
					if (Field == Fields.end())
					{
						continue;
					}
					const QLabel* Label = qobject_cast<QLabel*>(Details->labelForField(Field->second));
					const QString Caption = Label ? Label->text() : Field->second->property("text").toString();
					QAction* Action = PropertyLocks->addAction(Caption);
					Action->setObjectName(QString::fromStdString(Item.Id));
					Action->setCheckable(true);
					const FLock Lock{Layer.LayerId, Item.Id};
					Action->setChecked(std::ranges::contains(Scope.Locks, Lock));
					connect(Action, &QAction::triggered, this, [this, Lock](bool bOn)
					{
						Finish(Session->SetLock(Lock, bOn));
					});
				}
			}

			void BuildMultiple()
			{
				QScrollArea* Scroll = new QScrollArea;
				Scroll->setWidgetResizable(true);
				QWidget* Body = new QWidget;
				QFormLayout* Form = new QFormLayout(Body);
				Scroll->setWidget(Body);
				ControlPages->addWidget(Scroll);
				Form->addRow(BindText(new QLabel, "CommonValues"));
				const auto Common = [&](const char* Id, const QString& Label)
				{
					QLineEdit* Field = BindText(new QLineEdit, "Mixed", "placeholderText");
					Field->setObjectName("common." + QString(Id));
					Form->addRow(BindText(new QLabel, Label), Field);
					CommonFields.push_back({Id, Field});
					connect(Field, &QLineEdit::editingFinished, this, [this, Field, Id]()
					{
						if (!Field->isModified())
						{
							return;
						}
						Field->setModified(false);
						bool bValid = false;
						const double Value = Field->text().toDouble(&bValid);
						if (!bValid)
						{
							Status("EditError");
							Inspect();
							return;
						}
						std::vector<FCommand> Commands;
						for (const FLayerId& TargetId : Session->Scope().Selection)
						{
							Commands.emplace_back(FSet{TargetId, Id, "ratio", Value});
						}
						Finish(Session->Edit(Commands));
					});
				};
				Common("surface.opacity", "Opacity");
				Common("surface.emission", "Intensity");
				Common("surface.color.r", "Red");
				Common("surface.color.g", "Green");
				Common("surface.color.b", "Blue");
				Common("transform.scale.x", "ScaleX");
				Common("transform.scale.y", "ScaleY");
				Common("transform.scale.z", "ScaleZ");
			}

			void InspectMultiple(bool bLocked)
			{
				for (const FCommon& Row : CommonFields)
				{
					std::optional<double> Shared;
					for (const FEffectLayer& Layer : Document().Layers)
					{
						if (!std::ranges::contains(Session->Scope().Selection, Layer.LayerId))
						{
							continue;
						}
						const std::vector<FProperty> Items = Properties(Layer, Session->Scope());
						const auto Found = std::ranges::find(Items, Row.Id, &FProperty::Id);
						const double Value = std::get<double>(Found->Value);
						if (Shared && *Shared != Value)
						{
							Shared.reset();
							break;
						}
						Shared = Value;
					}
					const FScope Scope = Session->Scope();
					const bool bProtected = std::ranges::any_of(Scope.Locks, [&](const FLock& Lock)
					{
						return Lock.Property == Row.Id && std::ranges::contains(Scope.Selection, Lock.Target);
					});
					Row.Field->setEnabled(!bLocked && !bProtected);
					Row.Field->setText(Shared ? QString::number(*Shared, 'g', 15) : QString());
				}
			}

			void BuildControls()
			{
				QWidget* Controls = Panel("Controls", Qt::RightDockWidgetArea, 282);
				QVBoxLayout* Layout = new QVBoxLayout(Controls);
				Layout->setContentsMargins(0, 0, 0, 0);
				ControlPages = new QStackedWidget;
				Layout->addWidget(ControlPages);
				QLabel* Empty = BindText(new QLabel, "NoSelection");
				Empty->setAlignment(Qt::AlignCenter);
				ControlPages->addWidget(Empty);
				QScrollArea* Scroll = new QScrollArea;
				Scroll->setFrameShape(QFrame::NoFrame);
				Scroll->setWidgetResizable(true);
				ControlPages->addWidget(Scroll);
				BuildMultiple();
				QWidget* Body = new QWidget;
				Scroll->setWidget(Body);
				QFormLayout* Form = new QFormLayout(Body);
				Form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
				Form->setVerticalSpacing(3);
				Form->setContentsMargins(7, 5, 7, 5);
				Form->addRow(BindText(new QLabel, "Layer"), Name);
				Form->addRow(BindText(Visible, "Visible"), BindText(Locked, "Lock"));
				BuildDetails(Form);
				// 既存の設定欄を辞書のIDで引き、言語切替後も同じ項目を保護する。
				Fields = {{"name", Name}, {"visible", Visible}, {"emit.count", Count},
				    {"transform.scale.x", ScaleX}, {"transform.scale.y", ScaleY}, {"transform.scale.z", ScaleZ},
				    {"surface.emission", Intensity}, {"surface.color.r", Red}, {"surface.color.g", Green},
				    {"surface.color.b", Blue}, {"surface.blend", Blend}, {"shape.facing", Facing},
				    {"surface.image", Image}, {"surface.mask", Mask}, {"surface.dissolve.noise", Noise},
				    {"surface.sheet.loop", LoopSheet}, {"shape.asset", Mesh}, {"shape.source.points", PathButton}};
				for (const FNumber& Row : Numbers)
				{
					Fields.emplace(Row.Id, Row.Field);
				}
				for (QComboBox* Box : Choices)
				{
					Fields.emplace(Box->objectName().toStdString(), Box);
				}
				for (QDoubleSpinBox* Field : {ScaleX, ScaleY, ScaleZ})
				{
					Field->setDecimals(6);
					Field->setRange(0.000001, std::numeric_limits<double>::max());
					Field->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
					Field->setSingleStep(0.01);
				}
				Form->addRow(BindText(new QLabel, "ScaleX"), ScaleX);
				Form->addRow(BindText(new QLabel, "ScaleY"), ScaleY);
				Form->addRow(BindText(new QLabel, "ScaleZ"), ScaleZ);
				QToolButton* Emission = BindText(new QToolButton, "Emission");
				Emission->setObjectName("Section");
				Form->addRow(Emission);
				Form->addRow(BindText(new QLabel, "Count"), Count);
				QToolButton* Surface = BindText(new QToolButton, "Surface");
				Surface->setObjectName("Section");
				Form->addRow(Surface);
				Form->addRow(BindText(new QLabel, "Intensity"), Intensity);
				Form->addRow(BindText(new QLabel, "Red"), Red);
				Form->addRow(BindText(new QLabel, "Green"), Green);
				Form->addRow(BindText(new QLabel, "Blue"), Blue);
				for (QToolButton* Section : {Emission, Surface})
				{
					Section->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
					Section->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
					Section->setCheckable(true);
					Section->setChecked(true);
					Section->setArrowType(Qt::DownArrow);
					connect(Section, &QToolButton::toggled, Form, [this, Section, Form, Emission](bool bExpanded)
					{
						Section->setArrowType(bExpanded ? Qt::DownArrow : Qt::RightArrow);
						if (Section == Emission)
						{
							Form->setRowVisible(Count, bExpanded);
							return;
						}
						for (QDoubleSpinBox* Field : {Intensity, Red, Green, Blue})
						{
							Form->setRowVisible(Field, bExpanded);
						}
					});
				}
				Name->setObjectName("LayerName");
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
				Red->setObjectName("Red");
				ScaleX->setObjectName("ScaleX");
				Bind(ScaleX, "transform.scale.x");
				Bind(ScaleY, "transform.scale.y");
				Bind(ScaleZ, "transform.scale.z");
				Bind(Intensity, "surface.emission");
				Bind(Red, "surface.color.r");
				Bind(Green, "surface.color.g");
				Bind(Blue, "surface.color.b");
				QVBoxLayout* Assistant = new QVBoxLayout(Panel("Assistant", Qt::RightDockWidgetArea, 282));
				Assistant->setSpacing(4);
				Assistant->setContentsMargins(8, 4, 8, 6);
				BuildAI(Assistant);
				Assistant->addWidget(Proposal);
				Proposal->setTextFormat(Qt::PlainText);
				Proposal->setObjectName("Proposal");
				Proposal->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				Assistant->addWidget(BindText(Halve, "Halve"));
				Compare->setObjectName("Compare");
				Assistant->addWidget(Compare);
				QHBoxLayout* Actions = new QHBoxLayout;
				Actions->addWidget(BindText(Discard, "Discard"));
				Actions->addWidget(BindText(Accept, "Accept"));
				Assistant->addLayout(Actions);
				connect(Compare, &QPushButton::clicked, this, [this]()
				{
					bOriginal = !bOriginal;
					UpdateProposal();
					ShowDocument();
				});
				connect(Halve, &QPushButton::clicked, this, &FEditor::Propose);
				connect(Accept, &QPushButton::clicked, this, [this]()
				{
					FProposalChannel* Channel = ActiveChannel();
					Finish(Channel ? Channel->Accept() : Session->Accept(Request));
				});
				Discard->setObjectName("Discard");
				connect(Discard, &QPushButton::clicked, this, [this]()
				{
					if (FProposalChannel* Channel = ActiveChannel())
					{
						CancelModel();
						Channel->Discard();
					}
					else
					{
						Session->Discard();
					}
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
			static void SetBar(QTableWidgetItem* Bar, const FEffectLayer& Layer, double Duration)
			{
				Bar->setData(Qt::UserRole, Layer.StartTimeSeconds / Duration);
				Bar->setData(Qt::UserRole + 1, Layer.EndTimeSeconds / Duration);
				QVariantList Keys;
				for (const FEffectTrack& Track : Layer.Tracks)
				{
					if (Track.TimeAxis == ETimeAxis::Seconds)
					{
						for (const FEffectKey& Key : Track.Keys)
						{
							Keys.append(Key.Time / Duration);
						}
					}
				}
				Bar->setData(Qt::UserRole + 3, Keys);
				if (const FRateEmission* Rate = std::get_if<FRateEmission>(&Layer.Emission); Rate && Rate->ParticlesPerSecond > 0)
				{
					// 細線は停止後に残る可能性のある最長寿命の範囲。
					Bar->setData(Qt::UserRole + 4, std::min(1., (Layer.EndTimeSeconds + Rate->LifeSeconds[1]) / Duration));
				}
			}

			double SnapToKey(double Seconds) const
			{
				double Nearest = Seconds;
				std::int64_t Distance = std::numeric_limits<std::int64_t>::max();
				for (const FLayerId& Id : Session->Scope().Selection)
				{
					const auto Layer = std::ranges::find(Document().Layers, Id, &FEffectLayer::LayerId);
					for (const FEffectTrack& Track : Layer->Tracks)
					{
						if (Track.TimeAxis != ETimeAxis::Seconds)
						{
							continue;
						}
						for (const FEffectKey& Key : Track.Keys)
						{
							const std::int64_t Delta = std::abs(Ticks(Key.Time) - Ticks(Seconds));
							if (Delta < Distance || (Delta == Distance && Key.Time < Nearest))
							{
								Nearest = Key.Time;
								Distance = Delta;
							}
						}
					}
				}
				return Nearest;
			}

			struct FBarDrag
			{
				int Row;
				double Origin;
				double SecondsPerPixel;
				bool bStart;
				bool bEnd;
			};

			bool BeginBarDrag(const QMouseEvent& Mouse)
			{
				if (Mouse.button() != Qt::LeftButton || Mouse.modifiers() != Qt::NoModifier)
				{
					return false;
				}
				const QModelIndex Index = Rows->indexAt(Mouse.position().toPoint());
				if (Index.column() != 1)
				{
					return false;
				}
				const QRect Rect = Rows->visualRect(Index);
				const double X = Mouse.position().x() - Rect.left();
				const int Width = std::max(1, Rect.width() - 1);
				const double Left = Cursor->Display(Index.data(Qt::UserRole).toDouble()) * Width;
				const double Right = Cursor->Display(Index.data(Qt::UserRole + 1).toDouble()) * Width;
				if (X < Left || X > Right || std::abs(Mouse.position().y() - Rect.center().y()) > Rect.height() / 2 - 4)
				{
					return false;
				}
				Stop();
				Rows->setFocus(Qt::MouseFocusReason);
				Rows->setCurrentCell(Index.row(), 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
				if (!Session->BeginDrag())
				{
					return false;
				}
				// 短い区間にも中央の移動領域を残す。
				const double Handle = std::min(5., (Right - Left) / 3.);
				BarDrag = FBarDrag{Index.row(), Mouse.position().x(), Cursor->Duration * Cursor->Span / Width,
				                   Right - X > Handle, X - Left > Handle};
				return true;
			}

			bool UpdateBarDrag(double X)
			{
				const FEffectLayer& Layer = Document().Layers[static_cast<std::size_t>(BarDrag->Row)];
				const double Delta = (X - BarDrag->Origin) * BarDrag->SecondsPerPixel;
				const auto Shift = [Delta, Duration = Document().DurationSeconds](double Seconds)
				{
					// ピクセル差から秒への換算と加算で境界を越えた丸め誤差だけを戻す。
					const double Roundoff = 8. * std::numeric_limits<double>::epsilon() * Duration;
					const double Result = Seconds + Delta;
					if (Result < 0. && Result >= -Roundoff)
					{
						return 0.;
					}
					return Result > Duration && Result <= Duration + Roundoff ? Duration : Result;
				};
				std::vector<FCommand> Commands;
				if (BarDrag->bStart)
				{
					Commands.emplace_back(FSet{Layer.LayerId, "start", "s", Shift(Layer.StartTimeSeconds)});
				}
				if (BarDrag->bEnd)
				{
					Commands.emplace_back(FSet{Layer.LayerId, "end", "s", Shift(Layer.EndTimeSeconds)});
				}
				if (BarDrag->bStart && BarDrag->bEnd && !Layer.Tracks.empty())
				{
					const std::vector<FProperty> TrackFields = Properties(Layer, Session->Scope());
					for (const FEffectTrack& Track : Layer.Tracks)
					{
						if (Track.TimeAxis == ETimeAxis::Seconds)
						{
							const auto Field = std::ranges::find(TrackFields, Track.PropertyId, &FProperty::Id);
							if (Field == TrackFields.end())
							{
								return false;
							}
							for (FEffectKey Key : Track.Keys)
							{
								Key.Time = Shift(Key.Time);
								Commands.emplace_back(FPutKey{Layer.LayerId, Track.PropertyId, std::string(Field->Unit),
								                              Track.TimeAxis, std::move(Key)});
							}
						}
					}
				}
				return Session->UpdateDrag(Commands).has_value();
			}

			bool HandleBarInput(QObject* Object, QEvent* Event)
			{
				if (!BarDrag)
				{
					return Event->type() == QEvent::MouseButtonPress && BeginBarDrag(*static_cast<QMouseEvent*>(Event));
				}
				if (!Session->Candidate(true))
				{
					// 履歴や選択の変更で仮操作が失効した。更新中の画面を再構築しない。
					BarDrag.reset();
					return false;
				}
				if (Event->type() == QEvent::WindowDeactivate ||
				    (Object == BarViewport && (Event->type() == QEvent::UngrabMouse || Event->type() == QEvent::Hide)) ||
				    (Event->type() == QEvent::KeyPress && static_cast<QKeyEvent*>(Event)->key() == Qt::Key_Escape))
				{
					BarDrag.reset();
					Session->CancelDrag();
					Refresh();
					return Event->type() == QEvent::KeyPress;
				}
				if (Object != BarViewport || (Event->type() != QEvent::MouseMove && Event->type() != QEvent::MouseButtonRelease))
				{
					return false;
				}
				const QMouseEvent* Mouse = static_cast<QMouseEvent*>(Event);
				if (Event->type() == QEvent::MouseButtonRelease)
				{
					if (Mouse->button() != Qt::LeftButton)
					{
						return false;
					}
					const bool bMoved = Mouse->position().x() != BarDrag->Origin;
					const bool bValid = bMoved && UpdateBarDrag(Mouse->position().x());
					BarDrag.reset();
					if (bValid)
					{
						Finish(Session->CommitDrag());
					}
					else
					{
						Session->CancelDrag();
						Refresh();
						if (bMoved)
						{
							Status("EditError");
						}
					}
					return true;
				}
				if (!UpdateBarDrag(Mouse->position().x()))
				{
					Status("EditError");
				}
				if (!HasManualPreview())
				{
					SetBar(Rows->item(BarDrag->Row, 1), Document().Layers[static_cast<std::size_t>(BarDrag->Row)],
					       Document().DurationSeconds);
				}
				ShowDocument();
				return true;
			}

			void BuildTimeline()
			{
				QVBoxLayout* Layout = new QVBoxLayout(Panel("Timeline", Qt::BottomDockWidgetArea, 400));
				QHBoxLayout* Ruler = new QHBoxLayout;
				Layout->setContentsMargins(0, 0, 0, 0);
				Layout->setSpacing(0);
				Ruler->setSpacing(0);
				Stamp->setFixedWidth(248);
				Stamp->setObjectName("Time");
				Stamp->setAlignment(Qt::AlignCenter);
				Ruler->addWidget(Stamp);
				Ruler->addWidget(Cursor);
				Cursor->setRange(0, 10000);
				Cursor->setObjectName("Seek");
				Layout->addLayout(Ruler);
				QHBoxLayout* Tracks = new QHBoxLayout;
				Tracks->setSpacing(0);
				Layout->addLayout(Tracks);
				Tracks->addWidget(Rows);
				Tracks->addWidget(Animation, 1);
				Animation->hide();
				QVBoxLayout* Graph = new QVBoxLayout(Animation);
				Graph->setContentsMargins(0, 0, 0, 0);
				QHBoxLayout* Header = new QHBoxLayout;
				AnimationTitle->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				Header->addWidget(AnimationTitle, 1);
				AnimationEdit->setObjectName("AnimationEdit");
				Header->addWidget(BindText(AnimationEdit, "Curve"));
				connect(AnimationEdit, &QPushButton::clicked, Curve, &QPushButton::click);
				Graph->addLayout(Header);
				Chart->setObjectName("AnimationCurve");
				Graph->addWidget(Chart, 1);
				Rows->setMinimumHeight(112);
				Rows->setMaximumHeight(185);
				Rows->setColumnCount(2);
				Rows->horizontalHeader()->hide();
				Rows->verticalHeader()->hide();
				Rows->setFrameShape(QFrame::NoFrame);
				Rows->setColumnWidth(0, Stamp->width());
				Rows->verticalHeader()->setDefaultSectionSize(27);
				Rows->setAlternatingRowColors(true);
				Rows->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOn);
				Ruler->addSpacing(Rows->verticalScrollBar()->sizeHint().width());
				Rows->horizontalHeader()->setStretchLastSection(true);
				Rows->setSelectionBehavior(QAbstractItemView::SelectRows);
				Rows->setSelectionMode(QAbstractItemView::ExtendedSelection);
				Rows->setEditTriggers(QAbstractItemView::NoEditTriggers);
				Rows->setShowGrid(false);
				Rows->setItemDelegateForColumn(1, new FBar(Rows, *Cursor));
				BarViewport = Rows->viewport();
				Snap = BindText(View->addAction(QString()), "Snap");
				Snap->setObjectName("Snap");
				Snap->setCheckable(true);
				Cursor->Scrub = [this](double Seconds)
				{
					SetTime(Snap->isChecked() ? SnapToKey(Seconds) : Seconds);
				};
				connect(Rows, &QTableWidget::itemSelectionChanged, this, [this]()
				{
					std::vector<FLayerId> Targets;
					std::optional<FLayerId> Primary;
					for (const QModelIndex& Index : Rows->selectionModel()->selectedRows())
					{
						const FLayerId& Id = Document().Layers.at(static_cast<std::size_t>(Index.row())).LayerId;
						if (Index.row() == Rows->currentRow())
						{
							Primary = Id;
						}
						else
						{
							Targets.push_back(Id);
						}
					}
					if (Primary)
					{
						Targets.push_back(*Primary);
					}
					if (Session->Select(std::move(Targets)))
					{
						Inspect();
						ShowDocument();
					}
				});
				connect(Cursor, &QSlider::valueChanged, this, [this](int Value)
				{
					SetTime(Document().DurationSeconds * Value / Cursor->maximum());
				});
				connect(Cursor, &QSlider::sliderPressed, this, &FEditor::Stop);
			}

			FLayerId Target() const
			{
				const FScope Scope = Session->Scope();
				return Scope.Selection.empty() ? FLayerId{} : Scope.Selection.back();
			}

			void ApplyCommand(const FCommand& Command)
			{
				if (const FSet* Set = std::get_if<FSet>(&Command))
				{
					if (Set->Property == "surface.sheet.columns" || Set->Property == "surface.sheet.rows" ||
					    Set->Property == "surface.image")
					{
						const FEffectSurface& Surface = SelectedLayer().Surface;
						if (Surface.Sheet)
						{
							FSpriteSheet Grid = *Surface.Sheet;
							FAssetId Id = *Surface.ImageId;
							if (Set->Property == "surface.image")
							{
								const std::string* ImageId = std::get_if<std::string>(&Set->Value);
								Id.Value = ImageId ? *ImageId : "";
							}
							else
							{
								(Set->Property == "surface.sheet.columns" ? Grid.Columns : Grid.Rows) = std::get<std::uint32_t>(Set->Value);
							}
							if (!CanUseAsset(*Session, *Canvas, Id, &Grid))
							{
								Status("InvalidSheet");
								Inspect();
								return;
							}
						}
					}
				}
				Finish(Session->Edit(std::span<const FCommand>(&Command, 1)));
			}

			void RedoEdit()
			{
				const std::size_t Before = Document().Assets.size();
				const FEditResult Result = Session->Redo();
				// 別名保存で素材一覧を再構築した後は、取り消し中の素材が未読込になる。
				if (Result && Document().Assets.size() > Before && !Canvas->HasAsset(Document().Assets.back().AssetId))
				{
					LoadAssets();
				}
				Finish(Result);
			}

			void Finish(const FEditResult& Result)
			{
				if (!Result)
				{
					Status("EditError");
				}
				Refresh();
			}

			bool HasManualPreview() const
			{
				const FChanges* Drag = Session->Candidate(true);
				return Drag && !Drag->IsEmpty();
			}

			void UpdateLabels()
			{
				const FEffectDocument& Doc = Document();
				const QString Label = QString::fromStdString(Doc.Name);
				Title->setText("  " + Strings.Text(!HasManualPreview() && !bOriginal && Session->Candidate(false) ? "PreviewProposal" : "Composition") +
				               "     /     " + Label);
				Title->setToolTip(Label.toHtmlEscaped());
				Info->setText(Label);
				Info->setToolTip(Label.toHtmlEscaped());
				Metadata->setText(Strings.Text("Metadata").arg(Doc.Resolution[0]).arg(Doc.Resolution[1])
				    .arg(Doc.FramesPerSecond).arg(Doc.DurationSeconds).arg(Doc.Layers.size()));
			}

			void Refresh()
			{
				RefreshAssets();
				const QSignalBlocker Block(Rows);
				const FEffectDocument& Doc = Document();
				const QString Label = QString::fromStdString(Doc.Name);
				setWindowTitle(Label + (Session->IsDirty() ? " *" : "") + "   —   GameEffectEngine Editor");
				UpdateLabels();
				Cursor->Duration = Doc.DurationSeconds;
				Cursor->update();
				const FScope Scope = Session->Scope();
				Rows->setRowCount(0);
				const std::array<QColor, 4> Colors{QColor("#f4ab65"), QColor("#68b9f5"),
				                                   QColor("#bc97ee"), QColor("#66cbb8")};
				int Selected = -1;
				const FLayerId Id = Target();
				for (const FEffectLayer& Layer : Doc.Layers)
				{
					const int Row = Rows->rowCount();
					Rows->insertRow(Row);
					const QColor Tint = Colors[static_cast<std::size_t>(Row) % Colors.size()];
					const bool bLocked = std::ranges::contains(Scope.Locks, FLock{Layer.LayerId, {}});
					QTableWidgetItem* Item = new QTableWidgetItem(QString("  %1    %2   %3%4").arg(Row + 1)
					    .arg(Layer.bIsVisible ? "●" : "○", QString::fromStdString(Layer.Name), bLocked ? "  [L]" : ""));
					Item->setToolTip(QString::fromStdString(Layer.Name).toHtmlEscaped());
					Item->setForeground(Tint);
					Rows->setItem(Row, 0, Item);
					QTableWidgetItem* Bar = new QTableWidgetItem;
					Bar->setData(Qt::UserRole + 2, Tint);
					SetBar(Bar, Layer, Doc.DurationSeconds);
					Rows->setItem(Row, 1, Bar);
					if (std::ranges::contains(Scope.Selection, Layer.LayerId))
					{
						Rows->selectionModel()->select(Rows->model()->index(Row, 0),
						    QItemSelectionModel::Select | QItemSelectionModel::Rows);
					}
					if (Layer.LayerId == Id)
					{
						Selected = Row;
					}
				}
				if (Selected >= 0)
				{
					Rows->setCurrentCell(Selected, 0, QItemSelectionModel::NoUpdate);
				}
				Inspect();
				ShowDocument();
			}

			void Inspect()
			{
				const FScope Scope = Session->Scope();
				const bool bSelected = !Scope.Selection.empty();
				const bool bMultiple = Scope.Selection.size() > 1;
				const bool bLocked = std::ranges::any_of(Scope.Locks, [&](const FLock& Lock)
				{
					return Lock.Property.empty() && std::ranges::contains(Scope.Selection, Lock.Target);
				});
				ControlPages->setCurrentIndex(bMultiple ? 2 : bSelected ? 1 : 0);
				PropertyLocks->setEnabled(bSelected && !bMultiple && !bLocked);
				Duplicate->setEnabled(bSelected);
				Remove->setEnabled(bSelected && !bLocked);
				Up->setEnabled(!bMultiple && bSelected && !bLocked && Rows->currentRow() > 0);
				Down->setEnabled(!bMultiple && bSelected && !bLocked && Rows->currentRow() + 1 < Rows->rowCount());
				if (bMultiple)
				{
					InspectMultiple(bLocked);
					UpdateWorkspace();
					Count->setEnabled(false);
					UpdateProposal();
					return;
				}
				Locked->setChecked(bLocked);
				Locked->setEnabled(bSelected);
				Visible->setEnabled(bSelected && !bLocked);
				Name->setEnabled(bSelected && !bLocked);
				const auto Selected = std::ranges::find(Document().Layers, Target(), &FEffectLayer::LayerId);
				const FEffectLayer* Layer = Selected == Document().Layers.end() ? nullptr : &*Selected;
				if (Layer)
				{
					InspectDetails(*Layer, bLocked);
				}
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
				Set(ScaleX, Layer ? Layer->Transform.Scale[0] : 1, Layer && !bLocked);
				Set(ScaleY, Layer ? Layer->Transform.Scale[1] : 1, Layer && !bLocked);
				Set(ScaleZ, Layer ? Layer->Transform.Scale[2] : 1, Layer && !bLocked);
				Set(Count, Burst ? Burst->BurstCount : 0, Burst && !bLocked);
				Set(Intensity, Layer ? Layer->Surface.Emission : 0, Layer && !bLocked);
				Set(Red, Layer ? Layer->Surface.Color[0] : 0, Layer && !bLocked);
				Set(Green, Layer ? Layer->Surface.Color[1] : 0, Layer && !bLocked);
				Set(Blue, Layer ? Layer->Surface.Color[2] : 0, Layer && !bLocked);
				if (Layer)
				{
					for (const FLock& Lock : Scope.Locks)
					{
						if (Lock.Target == Layer->LayerId && Fields.contains(Lock.Property))
						{
							Fields.at(Lock.Property)->setEnabled(false);
						}
					}
					Import->setEnabled(Image->isEnabled());
					ImportMask->setEnabled(Mask->isEnabled());
					ImportNoise->setEnabled(Noise->isEnabled());
				}
				UpdateWorkspace();
				UpdateProposal();
			}

			void BuildAI(QVBoxLayout* Assistant)
			{
				QHBoxLayout* Connections = new QHBoxLayout;
				Connections->addWidget(BindText(Ask, "LocalModel"));
				Connections->addWidget(External);
				Assistant->addLayout(Connections);
				Ask->setObjectName("AskModel");
				External->setObjectName("External");
				Instance->setObjectName("Instance");
				Instance->setReadOnly(true);
				Instance->hide();
				Assistant->addWidget(Instance);
				Allow->setObjectName("AllowMcp");
				Assistant->addWidget(BindText(Allow, "AllowMcp"));
				Allow->hide();
				DetailsButton->setObjectName("ProposalDetails");
				Assistant->addWidget(BindText(DetailsButton, "ProposalDetails"));
				DetailsButton->hide();
				connect(DetailsButton, &QPushButton::clicked, this, [this]()
				{
					FProposalChannel* Channel = ActiveChannel();
					if (Channel)
					{
						QDialog Dialog(this);
						Dialog.setWindowTitle(Strings.Text("ProposalDetails"));
						QVBoxLayout Layout(&Dialog);
						QPlainTextEdit Text;
						Text.setReadOnly(true);
						QStringList Lines;
						const auto Format = [](const QJsonValue& Value)
						{
							if (Value.isNull())
							{
								return QStringLiteral("—");
							}
							if (Value.isObject())
							{
								return QString::fromUtf8(QJsonDocument(Value.toObject()).toJson());
							}
							const QByteArray Array = QJsonDocument(QJsonArray{Value}).toJson(QJsonDocument::Compact);
							return QString::fromUtf8(Array.mid(1, Array.size() - 2));
						};
						for (const QJsonValue& Entry : Channel->Differences())
						{
							const QJsonObject Change = Entry.toObject();
							Lines.append(Change.value("target").toString() + "  /  " + Change.value("property").toString() +
							    "  [" + Change.value("unit").toString() + "]");
							Lines.append(Strings.Text("BeforeValue") + "  " + Format(Change.value("before")));
							Lines.append(Strings.Text("AfterValue") + "  " + Format(Change.value("after")) + "\n");
						}
						Text.setPlainText(Lines.join("\n"));
						Layout.addWidget(&Text);
						Dialog.resize(640, 440);
						Dialog.exec();
					}
				});
				connect(Ask, &QPushButton::clicked, this, &FEditor::AskModel);
				connect(External, &QPushButton::clicked, this, [this]()
				{
					if (!Mcp.Instance().isEmpty())
					{
						Mcp.Stop();
						return;
					}
					if (Mcp.Listen().isEmpty())
					{
						Status("ConnectionError");
					}
					UpdateProposal();
					Instance->selectAll();
				});
				connect(Allow, &QPushButton::clicked, this, [this]()
				{
					const QString Current = Mcp.Instance();
					QMessageBox Dialog(QMessageBox::Question, Strings.Text("AllowMcp"),
					    Strings.Text("ShareScope") + "\n" + QString::fromStdString(Document().Name) + "\n" + Current,
					    QMessageBox::Yes | QMessageBox::No, this);
					Dialog.setTextFormat(Qt::PlainText);
					Dialog.setDefaultButton(QMessageBox::No);
					Dialog.setObjectName("Permission");
					if (Dialog.exec() == QMessageBox::Yes && Current == Mcp.Instance() && Mcp.IsReady())
					{
						Mcp.Allow();
					}
				});
				Mcp.Changed = [this]()
				{
					if (!Session)
					{
						return;
					}
					if (!Mcp.IsConnected() && Remote)
					{
						const bool bRestore = Remote->IsActive();
						Remote->Discard();
						Remote.reset();
						if (bRestore)
						{
							ShowDocument();
						}
					}
					if (Mcp.IsAllowed() && !Remote)
					{
						Remote.emplace(*Session, *Canvas, Presets);
					}
					UpdateProposal();
				};
				Mcp.Call = [this](const QString& Tool, const QJsonObject& Arguments)
				{
					const bool bWasPending = !Remote->Differences().isEmpty();
					const QJsonObject Result = Remote->Call(Tool, Arguments);
					if (bWasPending != !Remote->Differences().isEmpty())
					{
						Stop();
						bOriginal = false;
						ShowDocument();
					}
					UpdateProposalControls();
					return Result;
				};
			}

			FProposalChannel* ActiveChannel()
			{
				if (Remote && Remote->IsActive())
				{
					return &*Remote;
				}
				return Local && Local->IsActive() ? &*Local : nullptr;
			}

			void CancelModel()
			{
				if (Reply)
				{
					Reply->disconnect(this);
					Reply->abort();
					Reply->deleteLater();
					Reply = nullptr;
				}
			}

			void AskModel()
			{
				QDialog Dialog(this);
				Dialog.setObjectName("ModelDialog");
				Dialog.setWindowTitle(Strings.Text("LocalModel"));
				QFormLayout Form(&Dialog);
				QSpinBox Port;
				Port.setObjectName("ModelPort");
				Port.setRange(1, 65535);
				Port.setValue(QSettings().value("ModelPort", 1234).toInt());
				QLineEdit Model(QSettings().value("ModelName").toString());
				Model.setObjectName("ModelName");
				QPlainTextEdit Prompt;
				Prompt.setObjectName("Prompt");
				Form.addRow("127.0.0.1", &Port);
				Form.addRow(Strings.Text("ModelName"), &Model);
				Form.addRow(Strings.Text("Prompt"), &Prompt);
				QStringList Targets;
				for (const FLayerId& Id : Session->Scope().Selection)
				{
					const FEffectLayer& Layer = *std::ranges::find(Document().Layers, Id, &FEffectLayer::LayerId);
					Targets.append(QString::fromStdString(Layer.Name) + " (" + QString::fromStdString(Id.Value) + ")");
				}
				QLabel TargetList(QString::fromStdString(Document().Name) + " / " +
				    (Targets.isEmpty() ? Strings.Text("NewLayers") : Targets.join(", ")));
				TargetList.setTextFormat(Qt::PlainText);
				TargetList.setWordWrap(true);
				Form.addRow(&TargetList);
				QLabel Notice(Strings.Text("LocalScope"));
				Notice.setWordWrap(true);
				Form.addRow(&Notice);
				QPushButton Send(Strings.Text("SendModel"));
				Send.setObjectName("SendModel");
				Form.addRow(&Send);
				connect(&Send, &QPushButton::clicked, &Dialog, &QDialog::accept);
				if (Dialog.exec() != QDialog::Accepted)
				{
					return;
				}
				if (Prompt.toPlainText().trimmed().isEmpty() || Model.text().trimmed().isEmpty())
				{
					Status("RequestError");
					return;
				}
				const QString Mode = Document().Layers.empty() ? "create" : "edit";
				QJsonObject Context = Local->Call("gee_begin", {{"mode", Mode}});
				if (Context.contains("code"))
				{
					Status("RequestError");
					return;
				}
				// 直接依頼では既定例を送り、MCP ホスト向けの全定義は含めない。
				Context.remove("layerDefinitions");
				QSettings().setValue("ModelPort", Port.value());
				QSettings().setValue("ModelName", Model.text().trimmed());
				Reply = AI::RequestProposal(Network, Port.value(), Model.text().trimmed(), Prompt.toPlainText(), Context);
				connect(Reply, &QNetworkReply::finished, this, [this]()
				{
					const QJsonObject ProposalData = AI::ReadProposal(*Reply);
					Reply->deleteLater();
					Reply = nullptr;
					const QJsonObject Result = Local->Call("gee_propose", ProposalData);
					if (!Result.contains("proposalId"))
					{
						Local->Discard();
						Status(Result.value("code") == "staleRequest" ? "Expired" :
						       ProposalData.isEmpty() ? "ConnectionError" : "InvalidProposal");
					}
					else
					{
						Stop();
						bOriginal = false;
						ShowDocument();
					}
					UpdateProposalControls();
				});
				UpdateProposalControls();
			}

			// 作品の交換・終了時には以前の接続と通信中の依頼を持ち越さない。
			void EndConnections()
			{
				CancelModel();
				if (!Mcp.Instance().isEmpty())
				{
					Mcp.Stop();
				}
				Local.reset();
				Remote.reset();
			}

			void UpdateProposal()
			{
				const bool bWasPending = Session->Candidate(false) != nullptr;
				if (Local && Local->Expire())
				{
					CancelModel();
					Status("Expired");
				}
				if (Remote && Remote->Expire())
				{
					Status("Expired");
				}
				// 言語切替など、後続の再描画がない経路でも失効した候補を画面に残さない。
				if (bWasPending && !Session->Candidate(false))
				{
					bOriginal = false;
					ShowDocument();
				}
				UpdateProposalControls();
			}

			// 通信の入口で検査済みの場合、同じ操作で素材を再度読み込まない。
			void UpdateProposalControls()
			{
				const FProposalChannel* Channel = ActiveChannel();
				const bool bPending = Session->Candidate(false) != nullptr;
				const bool bListening = !Mcp.Instance().isEmpty();
				External->setText(Strings.Text(Mcp.IsAllowed() ? "DisconnectMcp" : bListening ? "StopMcp" : "StartMcp"));
				Instance->setVisible(bListening);
				Instance->setText(Mcp.Instance());
				Allow->setVisible(Mcp.IsReady() && !Mcp.IsAllowed());
				Ask->setEnabled(!Channel && !bPending && (Document().Layers.empty() || !Session->Scope().Selection.empty()));
				DetailsButton->setVisible(Channel && bPending);
				Halve->setEnabled(Count->isEnabled() && Count->value() > 0 && !bPending && !Channel);
				Accept->setEnabled(bPending);
				Discard->setEnabled(bPending || Channel);
				Halve->setVisible(!bPending);
				Compare->setVisible(bPending);
				Compare->setText(Strings.Text(bOriginal ? "Candidate" : "Compare"));
				if (Channel)
				{
					Proposal->setText(bPending ? Strings.Text("PendingChanges") + " " + QString::number(Channel->Differences().size())
					                           : Strings.Text("WaitingModel"));
				}
				else if (Session->Scope().Selection.size() != 1)
				{
					Proposal->setText(Strings.Text("Idle"));
				}
				else
				{
					Proposal->setText(bPending ? Strings.Text("Difference").arg(OriginalCount).arg(OriginalCount / 2)
					    : (Locked->isChecked() ? Strings.Text("Locked") : (Count->isEnabled() ? Name->text() : Strings.Text("Choose"))));
				}
				Proposal->setToolTip(Proposal->text().toHtmlEscaped());
			}

			void Propose()
			{
				Stop();
				const std::expected<std::string, FValidationError> Id = Session->BeginRequest(EMode::Edit);
				if (!Id)
				{
					Status("RequestError");
					return;
				}
				Request = *Id;
				bOriginal = false;
				OriginalCount = static_cast<std::uint32_t>(Count->value());
				const std::array<FCommand, 1> Commands{FSet{Target(), "emit.count", "count",
				                                            OriginalCount / 2}};
				Finish(Session->Propose(Request, Commands));
			}

			void ShowDocument()
			{
				// 通信応答で再表示するときも、操作中のバーと画面は同じ仮値を使う。
				const bool bDrag = HasManualPreview();
				UpdateLabels();
				if (bDrag || (!bOriginal && Session->Candidate(false)))
				{
					const std::expected<FEffectDocument, FValidationError> Candidate = Session->Preview(bDrag);
					if (Candidate)
					{
						if (bDrag && BarDrag)
						{
							SetBar(Rows->item(BarDrag->Row, 1), Candidate->Layers[static_cast<std::size_t>(BarDrag->Row)],
							       Candidate->DurationSeconds);
						}
						Canvas->SetDocument(*Candidate);
						Seek();
						return;
					}
				}
				Canvas->SetDocument(Document());
				Seek();
			}

			double LastFrameTime() const
			{
				const double Fps = Document().FramesPerSecond;
				// 秒数と fps の積の丸め誤差で終端と同じコマを含めない。
				const double Frame = std::floor(Document().DurationSeconds * Fps);
				return Ticks(Frame / Fps) >= Ticks(Document().DurationSeconds) ? (Frame - 1.) / Fps : Frame / Fps;
			}

			void SetTime(double Seconds)
			{
				// スライダーの表示分解能によってコマ送りの時刻を丸めない。
				PositionSeconds = std::clamp(Seconds, 0., std::max(0., Document().DurationSeconds - 1e-9));
				const QSignalBlocker Block(Cursor);
				Cursor->setValue(qRound(PositionSeconds / Document().DurationSeconds * Cursor->maximum()));
				Seek();
			}

			void Seek()
			{
				Cursor->Progress = PositionSeconds / Document().DurationSeconds;
				Cursor->update();
				Rows->viewport()->update();
				Stamp->setText(QString("  %1 s    /    %2 s").arg(PositionSeconds, 0, 'f', 3).arg(Document().DurationSeconds));
				Canvas->Seek(PositionSeconds);
				if (Workspace->currentIndex() == 1 && !Chart->isHidden())
				{
					Chart->Seek(PositionSeconds);
				}
			}

			void Step(int Delta)
			{
				Stop();
				const double Fps = Document().FramesPerSecond;
				const double Frame = std::round(std::min(PositionSeconds, LastFrameTime()) * Fps);
				SetTime(std::min((Frame + Delta) / Fps, LastFrameTime()));
			}

			void UpdatePlay()
			{
				Play->setText(Strings.Text(Timer.isActive() ? "Pause" : "Play"));
				Play->setIcon(MediaIcon(Timer.isActive() ? QStyle::SP_MediaPause : QStyle::SP_MediaPlay));
			}

			void Stop()
			{
				Timer.stop();
				UpdatePlay();
			}

			void Toggle()
			{
				if (Timer.isActive())
				{
					Stop();
					return;
				}
				Start = PositionSeconds;
				Clock.start();
				Timer.start(16);
				UpdatePlay();
			}

			bool Save(bool bNew)
			{
				Stop();
				QString Path;
				if (bNew || bNeedsPath)
				{
					Path = QFileDialog::getSaveFileName(this, Strings.Text("SaveNew"), "Effect.gee.json",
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
						QMessageBox::warning(this, Strings.Text("Save"), Strings.Text("Exists"));
						return false;
					}
				}
				const std::expected<void, FDocumentError> Result = Session->Save(std::filesystem::path(Path.toStdWString()));
				if (!Result)
				{
					ShowFailure(this, Strings, Result.error());
					return false;
				}
				if (!Path.isEmpty())
				{
					bNeedsPath = false;
					LoadAssets();
					Remember(Path);
				}
				else if (!Session->MissingAssetsAtSave().empty())
				{
					// 上書きでは他の素材を再読込せず、保存時に判明した欠損だけを通知する。
					QStringList Invalid;
					for (const FMissingAsset& Missing : Session->MissingAssetsAtSave())
					{
						const auto Asset = std::ranges::find(Document().Assets, Missing.AssetId, &FEffectAsset::AssetId);
						QStringList Users;
						for (const FLayerId& Id : Missing.Layers)
						{
							const auto Layer = std::ranges::find(Document().Layers, Id, &FEffectLayer::LayerId);
							Users.append(QString::fromStdString(Layer->Name) + " [" + QString::fromStdString(Id.Value) + "]");
						}
						Invalid.append(QString::fromStdString(Asset->RelativePath) + "  " + Users.join(", "));
					}
					QMessageBox Dialog(QMessageBox::Warning, Strings.Text("Save"),
					    Strings.Text("InvalidAssets") + "\n" + Invalid.join("\n"), QMessageBox::Ok, this);
					Dialog.setTextFormat(Qt::PlainText);
					Dialog.exec();
				}
				Refresh();
				Status("Saved");
				return true;
			}

			bool CanLeave()
			{
				Stop();
				if (!Session || !Session->IsDirty())
				{
					return true;
				}
				QMessageBox Dialog(QMessageBox::Question, Strings.Text("Unsaved"), Strings.Text("Confirm"),
				    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, this);
				Dialog.button(QMessageBox::Save)->setText(Strings.Text("Save"));
				Dialog.button(QMessageBox::Discard)->setText(Strings.Text("Discard"));
				Dialog.button(QMessageBox::Cancel)->setText(Strings.Text("Cancel"));
				Dialog.setDefaultButton(QMessageBox::Save);
				const int Choice = Dialog.exec();
				return Choice == QMessageBox::Discard || (Choice == QMessageBox::Save && Save(false));
			}

			static QString SamplePath()
			{
				return QCoreApplication::applicationDirPath() + "/SolarBurst.gee.json";
			}

			QWidget* BuildStart(QAction* NewProject, QAction* OpenProject, QAction* Sample)
			{
				QWidget* StartPage = new QWidget;
				StartPage->setObjectName("StartPage");
				QVBoxLayout* Layout = new QVBoxLayout(StartPage);
				Layout->setContentsMargins(30, 20, 30, 20);
				Layout->addStretch();
				QWidget* Home = new QWidget;
				Home->setMaximumWidth(780);
				Home->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
				QVBoxLayout* Content = new QVBoxLayout(Home);
				Content->setSpacing(14);
				QLabel* Wordmark = new QLabel("GameEffectEngine");
				Wordmark->setObjectName("Wordmark");
				Content->addWidget(Wordmark);
				QHBoxLayout* Commands = new QHBoxLayout;
				Commands->setSpacing(10);
				for (QAction* Action : {NewProject, OpenProject, Sample})
				{
					QPushButton* Button = new QPushButton(Action->text());
					Button->setObjectName(Action == NewProject ? "StartNew" : "StartAction");
					Button->setIcon(MediaIcon(Action == NewProject ? QStyle::SP_FileIcon :
					    (Action == Sample ? QStyle::SP_MediaPlay : QStyle::SP_DirOpenIcon)));
					connect(Button, &QPushButton::clicked, Action, &QAction::trigger);
					connect(Action, &QAction::changed, Button, [Button, Action]() { Button->setText(Action->text()); });
					Commands->addWidget(Button, 1);
				}
				Content->addLayout(Commands);
				Content->addSpacing(16);
				QLabel* Heading = BindText(new QLabel, "Recent");
				Heading->setObjectName("RecentHeading");
				Content->addWidget(Heading);
				QScrollArea* List = new QScrollArea;
				List->setWidgetResizable(true);
				List->setFrameShape(QFrame::NoFrame);
				List->setFixedHeight(186);
				QWidget* RowsBody = new QWidget;
				QVBoxLayout* Items = new QVBoxLayout(RowsBody);
				Items->setContentsMargins(0, 0, 0, 0);
				Items->setSpacing(2);
				List->setWidget(RowsBody);
				Content->addWidget(List);
				const QStringList Paths = RecentPaths();
				if (Paths.isEmpty())
				{
					QLabel* Empty = BindText(new QLabel, "NoRecent");
					Empty->setObjectName("NoRecent");
					Empty->setAlignment(Qt::AlignCenter);
					Items->addWidget(Empty);
				}
				for (const QString& Path : Paths)
				{
					QPushButton* Button = new QPushButton(QDir::toNativeSeparators(Path).replace("&", "&&"));
					Button->setObjectName("RecentEntry");
					Button->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
					Button->setToolTip(Path.toHtmlEscaped());
					connect(Button, &QPushButton::clicked, this, [this, Path]() { OpenPath(Path); });
					Items->addWidget(Button);
				}
				if (!Paths.isEmpty())
				{
					Items->addStretch();
				}
				UpdateRecent(Paths);
				QHBoxLayout* Center = new QHBoxLayout;
				Center->addStretch(1);
				Center->addWidget(Home, 9);
				Center->addStretch(1);
				Layout->addLayout(Center);
				Layout->addStretch();
				return StartPage;
			}

			QStringList RecentPaths() const
			{
				return QSettings().value("RecentProjects").toStringList();
			}

			void UpdateRecent(const QStringList& Paths)
			{
				Recent->clear();
				Recent->setEnabled(!Paths.isEmpty());
				for (const QString& Path : Paths)
				{
					Recent->addAction(QDir::toNativeSeparators(Path).replace("&", "&&"), this,
					    [this, Path]() { OpenPath(Path); });
				}
			}

			void Remember(const QString& Path)
			{
				constexpr int RecentLimit = 8;
				QStringList Paths = RecentPaths();
				const QString Absolute = QFileInfo(Path).absoluteFilePath();
				Paths.removeIf([&Absolute](const QString& Item) { return Item.compare(Absolute, Qt::CaseInsensitive) == 0; });
				Paths.prepend(Absolute);
				Paths = Paths.mid(0, RecentLimit);
				QSettings().setValue("RecentProjects", Paths);
				// 操作中のメニュー項目をシグナル処理の途中で破棄しない。
				QTimer::singleShot(0, this, [this]() { UpdateRecent(RecentPaths()); });
			}

			void Activate(FLoadedDocument Loaded, bool bRequireSaveAs)
			{
				EndConnections();
				Session = std::make_unique<FEditSession>(std::move(Loaded));
				Local.emplace(*Session, *Canvas, Presets);
				if (!Document().Layers.empty())
				{
					Session->Select({Document().Layers.front().LayerId}).value();
				}
				LoadAssets();
				bNeedsPath = bRequireSaveAs;
				Perspective->setChecked(true);
				Canvas->ResetCamera();
				Request.clear();
				bOriginal = false;
				if (Pages->currentIndex() == 0)
				{
					Pages->widget(0)->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
					Pages->setCurrentIndex(1);
					// 最初の保存通知でプレビューの寸法が変わらないよう、作品を開く時点で領域を確保する。
					statusBar()->show();
					ProjectTools->show();
					setContextMenuPolicy(Qt::DefaultContextMenu);
					View->setEnabled(true);
					for (QAction* Action : ProjectActions)
					{
						Action->setEnabled(true);
					}
					for (QDockWidget* Dock : ProjectDocks)
					{
						Dock->show();
					}
					// 初期配分だけを調整し、ドック再接続時の寸法を制約しない。
					QDockWidget* Project = findChild<QDockWidget*>("Project");
					QDockWidget* Library = findChild<QDockWidget*>("Library");
					resizeDocks({Project, Library}, {Project->minimumSizeHint().height(), height() - Project->minimumSizeHint().height()},
					            Qt::Vertical);
					// 作品を初めて開いた時点で全パネルが表示された標準配置を記録する。
					DefaultLayout = saveState();
					const QByteArray Layout = QSettings().value("WorkspaceLayout").toByteArray();
					if (!Layout.isEmpty())
					{
						restoreState(Layout);
					}
				}
				const QSignalBlocker Block(Cursor);
				Cursor->Begin = 0;
				Cursor->Span = 1;
				PositionSeconds = 0.;
				Cursor->setValue(0);
				Refresh();
			}

			void NewProject()
			{
				Stop();
				std::optional<FEffectDocument> Created = CreateProject(this, Strings);
				if (Created && CanLeave())
				{
					Activate(FLoadedDocument{std::move(*Created), {}}, true);
				}
			}

			void Open()
			{
				Stop();
				const QString Path = QFileDialog::getOpenFileName(this, Strings.Text("Open"), {}, "GameEffectEngine (*.json)");
				if (!Path.isEmpty())
				{
					OpenPath(Path);
				}
			}

			void OpenPath(const QString& Path)
			{
				if (!CanLeave())
				{
					return;
				}
				std::expected<FLoadedDocument, FDocumentError> Next = LoadDocument(std::filesystem::path(Path.toStdWString()));
				if (!Next)
				{
					ShowFailure(this, Strings, Next.error());
					return;
				}
				const bool bSample = QFileInfo(Path) == QFileInfo(SamplePath());
				Activate(std::move(*Next), bSample);
				if (!bSample)
				{
					Remember(Path);
				}
			}

			struct FNumber
			{
				const char* Id;
				QDoubleSpinBox* Field;
				QLabel* Label;
			};
			struct FCommon
			{
				const char* Id;
				QLineEdit* Field;
			};
			std::vector<FCommon> CommonFields;
			std::vector<FNumber> Numbers;
			std::vector<QComboBox*> Choices;
			QComboBox* EmissionMode = new QComboBox;
			QPushButton* PathButton = new QPushButton;
			QFormLayout* Details = nullptr;
			std::map<std::string, QWidget*> Fields;
			QMenu* PropertyLocks = nullptr;
			QAction* Duplicate = nullptr;
			QAction* Remove = nullptr;
			QAction* Up = nullptr;
			QAction* Down = nullptr;
			QComboBox* Zoom = nullptr;
			QComboBox* Attribute = new QComboBox;
			QPushButton* Curve = new QPushButton;
			QComboBox* Blend = new QComboBox;
			QComboBox* Facing = new QComboBox;
			FAssetList* Assets = new FAssetList;
			QComboBox* Image = new FAssetSlot(*Assets);
			QComboBox* Mask = new FAssetSlot(*Assets);
			QComboBox* Noise = new FAssetSlot(*Assets);
			QComboBox* Mesh = new FAssetSlot(*Assets);
			QCheckBox* Sheet = new QCheckBox;
			QCheckBox* LoopSheet = new QCheckBox;
			QPushButton* ImportMask = new QPushButton;
			QPushButton* ImportNoise = new QPushButton;
			QPushButton* Import = new QPushButton;
			QComboBox* Workspace = new QComboBox;
			QWidget* Animation = new QWidget;
			QLabel* AnimationTitle = new QLabel;
			QPushButton* AnimationEdit = new QPushButton;
			FCurveView* Chart = new FCurveView;
			QLabel* NodeTitle = new QLabel;
			std::array<QLabel*, 4> NodeCards{};
			QStackedWidget* Pages = new QStackedWidget;
			QStackedWidget* ControlPages = nullptr;
			QMenu* Recent = nullptr;
			QToolBar* ProjectTools = nullptr;
			QList<QAction*> ProjectActions;
			QList<QDockWidget*> ProjectDocks;
			QByteArray DefaultLayout;
			FLocalization& Strings;
			QList<FCaption> Captions;
			std::optional<bool> PendingLanguage;
			QPointer<QObject> CompositionTarget;
			bool bOriginal = false;
			std::uint32_t OriginalCount = 0;
			QString StatusKey;
			QLabel* Metadata = new QLabel;
			QLineEdit* AssetSearch = new QLineEdit;
			QComboBox* AssetKind = new QComboBox;
			QLineEdit* Search = new QLineEdit;
			QList<QPushButton*> PresetButtons;
			QPushButton* Compare = new QPushButton;
			const std::array<FEffectLayer, 11> Presets = BuiltInPresets();
			std::unique_ptr<FEditSession> Session;
			bool bNeedsPath = true;
			AI::FMcpConnection Mcp;
			QNetworkAccessManager Network;
			QPointer<QNetworkReply> Reply;
			std::optional<FProposalChannel> Local;
			std::optional<FProposalChannel> Remote;
			QPushButton* Ask = new QPushButton;
			QPushButton* External = new QPushButton;
			QPushButton* Allow = new QPushButton;
			QLineEdit* Instance = new QLineEdit;
			QPushButton* DetailsButton = new QPushButton;
			std::string Request;
			QMenu* View = nullptr;
			QAction* Play = nullptr;
			QAction* LoopPlayback = nullptr;
			FComposition* Canvas = new FComposition;
			QRadioButton* Perspective = new QRadioButton;
			QLabel* Title = new QLabel;
			QLabel* Info = new QLabel;
			QLineEdit* Name = new QLineEdit;
			QCheckBox* Visible = new QCheckBox;
			QCheckBox* Locked = new QCheckBox;
			QDoubleSpinBox* ScaleX = new QDoubleSpinBox;
			QDoubleSpinBox* ScaleY = new QDoubleSpinBox;
			QDoubleSpinBox* ScaleZ = new QDoubleSpinBox;
			QDoubleSpinBox* Count = new QDoubleSpinBox;
			QDoubleSpinBox* Intensity = new QDoubleSpinBox;
			QDoubleSpinBox* Red = new QDoubleSpinBox;
			QDoubleSpinBox* Green = new QDoubleSpinBox;
			QDoubleSpinBox* Blue = new QDoubleSpinBox;
			QLabel* Proposal = new QLabel;
			QPushButton* Halve = new QPushButton;
			QPushButton* Accept = new QPushButton;
			QPushButton* Discard = new QPushButton;
			QTableWidget* Rows = new QTableWidget;
			QAction* Snap = nullptr;
			QWidget* BarViewport = nullptr;
			std::optional<FBarDrag> BarDrag;
			FTimeRuler* Cursor = new FTimeRuler;
			QLabel* Stamp = new QLabel;
			QTimer Timer;
			QElapsedTimer Clock;
			double Start = 0;
			double PositionSeconds = 0;
		};
	}
	int Run()
	{
		FLocalization Strings;
		FEditor Window(Strings);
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
	if (Count >= 2 && std::string_view(Arguments[1]) == "--mcp")
	{
		QCoreApplication Bridge(Count, Arguments);
		return Count == 3 ? GEE::AI::RunBridge(QString::fromLocal8Bit(Arguments[2])) : 2;
	}
	QApplication App(Count, Arguments);
	App.setStyle("Fusion");
	QPalette Palette = App.palette();
	Palette.setColor(QPalette::ButtonText, QColor("#d4d7de"));
	Palette.setColor(QPalette::Text, QColor("#d4d7de"));
	Palette.setColor(QPalette::WindowText, QColor("#d4d7de"));
	Palette.setColor(QPalette::Button, QColor("#353741"));
	App.setPalette(Palette);
	App.setOrganizationName("GameEffectEngine");
	App.setApplicationName("GameEffectEngine");
#ifdef GEE_SMOKE
	if (App.arguments().contains("--smoke-test"))
	{
		App.setApplicationName("GameEffectEngineSmoke");
		if (!App.arguments().contains("--work-load") && !App.arguments().contains("--effects-load") &&
		    !App.arguments().contains("--area-load") && !App.arguments().contains("--spatial-load"))
		{
			QSettings().remove("RecentProjects");
		}
		if (!App.arguments().contains("--layout-restore"))
		{
			QSettings().remove("WorkspaceLayout");
		}
		QSettings().setValue("PreviewApi", App.arguments().contains("--gpu") ? App.arguments().last() : QString("CPU"));
		QSettings().setValue("DisplayLanguage", "ja-JP");
	}
#endif
	// Windows に日本語の追加フォントがない場合も、同梱書体で表示する。
	const QString FontPath = QApplication::applicationDirPath() + "/BIZUDPGothic-Regular.ttf";
	if (QFileInfo::exists(FontPath))
	{
		QFontDatabase::addApplicationFont(FontPath);
	}
	App.setStyleSheet(R"(
		QWidget { font-family: "Yu Gothic UI", "BIZ UDPGothic", "Segoe UI"; font-size: 13px; color: #d4d7de; background: #24262b; }
		QWidget#StartPage, QWidget#StartPage QWidget { background: #191b20; }
		QWidget#StartPage QLabel#Wordmark { font-size: 32px; font-weight: 600; color: #e6edf7; padding: 0 0 14px 0; }
		QWidget#StartPage QPushButton { background: #30343d; padding: 13px 6px; border: 1px solid #424854; border-radius: 4px; }
		QWidget#StartPage QPushButton#StartNew { background: #185798; border-color: #3982c7; color: white; }
		QWidget#StartPage QPushButton#RecentEntry { text-align: left; padding: 9px 14px; background: #23262d; border: none; }
		QWidget#StartPage QPushButton:hover, QWidget#StartPage QPushButton#StartNew:hover, QWidget#StartPage QPushButton#RecentEntry:hover { background: #315e88; }
		QWidget#StartPage QLabel#RecentHeading { font-size: 15px; padding: 5px 0 10px; border-bottom: 1px solid #393d46; color: #b8d9ff; }
		QWidget#StartPage QLabel#NoRecent { color: #959fae; }
		QMainWindow, QMainWindow::separator { background: #121318; }
		QMainWindow::separator { width: 4px; height: 4px; }
		QMainWindow::separator:hover { background: #529fda; }
		QDockWidget::title, QLabel#CompositionTitle { background: #2e3036; padding: 7px; border-bottom: 1px solid #17181c; color: #e1e4eb; }
		QLabel#CompositionTitle { border-bottom: 2px solid #65b4fa; }
		QMenuBar, QToolBar { background: #202127; spacing: 4px; padding: 3px; border: none; }
		QMenuBar::item, QToolButton, QLabel { background: transparent; padding: 4px; }
		QMenu::item { padding: 6px 25px; }
		QToolBar::separator { width: 1px; background: #444751; margin: 4px; }
		QLabel#Brand, QLabel#ProjectName { color: #92caff; font-size: 16px; }
		QComboBox#Workspace { color: #8fc6ff; border-bottom: 2px solid #8fc6ff; }
		QToolButton#Section { color: #e4e6ec; background: #32353d; padding: 1px 4px; border: none; }
		QLabel#Time { font-family: Consolas; color: #70bcff; font-size: 15px; }
		QLabel#Proposal { color: #93cfff; }
		QPushButton { background: #383b44; padding: 5px 9px; border-radius: 3px; }
		QPushButton#Preset { text-align: left; background: #2c2f36; padding: 3px 7px; }
		QPushButton#Accept:enabled { background: #216db3; color: white; }
		QToolButton:hover, QPushButton:hover, QPushButton#Preset:hover, QMenu::item:selected, QMenuBar::item:selected { background: #375675; }
		QPushButton:disabled, QDoubleSpinBox:disabled { color: #818690; background: #2b2c32; }
		QComboBox, QLineEdit, QDoubleSpinBox { background: #191b20; color: #80c6ff; padding: 3px; border: 1px solid #393c44; }
		QLineEdit:focus, QDoubleSpinBox:focus { border-color: #67baff; }
		QTableWidget { border: 0; background: #202126; alternate-background-color: #272930; selection-background-color: #354c63; selection-color: #fff; }
		QTableWidget::item:selected { color: white; background: #354c63; }
		QScrollBar:vertical { background: #202126; width: 12px; }
		QScrollBar::handle:vertical { background: #51545c; min-height: 14px; border-radius: 4px; }
		QScrollBar::add-line:vertical, QScrollBar::sub-line:vertical { height: 0; }
		QRadioButton { spacing: 5px; }
		QRadioButton:checked { color: #80c6ff; }
		QRadioButton::indicator { width: 9px; height: 9px; border-radius: 5px; border: 1px solid #737884; background: #181a20; }
		QRadioButton::indicator:checked { background: #63b6ff; border-color: #b1ddff; }
		QCheckBox::indicator:checked { background: #4598e5; border: 2px solid #aad9ff; }
		QCheckBox::indicator:unchecked { background: #191a1e; border: 1px solid #61646c; }
	)");
	return GEE::Editor::Run();
}
