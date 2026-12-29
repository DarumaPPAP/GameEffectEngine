#include "Composition.h"
#include "Localization.h"
#include "TimeRuler.h"
#include <QActionGroup>
#include <QInputMethodEvent>
#include <QSettings>
#include <QScreen>
#include <QStyle>
#include <QToolButton>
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
		QIcon PresetIcon(const FEffectLayer& Layer)
		{
			QPixmap Image(56, 56);
			Image.setDevicePixelRatio(2);
			Image.fill(QColor("#171a20"));
			QPainter Painter(&Image);
			Painter.setRenderHint(QPainter::Antialiasing);
			Painter.translate(14, 14);
			const FArcShape* Arc = std::get_if<FArcShape>(&Layer.Shape);
			if (!Arc)
			{
				Painter.setPen(QPen(QColor("#ffb76e"), 1.4));
				for (int I = 0; I < 12; ++I)
				{
					Painter.drawLine(0, 3, 0, I % 2 ? 7 : 11);
					Painter.rotate(30);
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
			Dialog.setDetailedText(QString::fromStdString(Error.Reason));
			Dialog.exec();
		}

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
				Painter->fillRect(R, QColor(Option.state.testFlag(QStyle::State_Selected) ? "#242e39" : "#1c1d21"));
				for (int I = 0; I <= 10; ++I)
				{
					Painter->fillRect(X + W * I / 10, R.top(), 1, R.height(), QColor("#35363b"));
				}
				const int Start = qRound(Index.data(Qt::UserRole).toDouble() * W);
				const int End = qRound(Index.data(Qt::UserRole + 1).toDouble() * W);
				const QColor Color = Index.data(Qt::UserRole + 2).value<QColor>();
				Painter->fillRect(X + Start, R.top() + 4, End - Start, R.height() - 8, Color.darker(136));
				Painter->fillRect(X + Start, R.top() + 4, End - Start, 2, Color);
				const QVariantList Keys = Index.data(Qt::UserRole + 3).toList();
				Painter->setPen(QColor("#22262c"));
				Painter->setBrush(QColor("#edf1f5"));
				for (const QVariant& Key : Keys)
				{
					const int K = X + qRound(Key.toDouble() * (W - 1));
					const int Y = R.center().y();
					Painter->drawPolygon(QPolygon{QPoint(K, Y - 5), QPoint(K + 5, Y), QPoint(K, Y + 5), QPoint(K - 5, Y)});
				}
				Painter->fillRect(X + qRound(Progress * (W - 1)), R.top(), 2, R.height(), QColor("#5fc0ff"));
				Painter->restore();
			}
		};

		class FEditor final : public QMainWindow
		{
		public:
			FEditor(FLoadedDocument Loaded, FLocalization& Language)
			    : Strings(Language), Presets(Loaded.Document), Session(std::make_unique<FEditSession>(std::move(Loaded)))
			{
				resize(QSize(1460, 920).boundedTo(screen()->availableGeometry().size() - QSize(32, 72)));
				Title->setTextFormat(Qt::PlainText);
				Title->setObjectName("CompositionTitle");
				Title->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
				setDockOptions(AllowTabbedDocks | AllowNestedDocks);
				setCorner(Qt::BottomLeftCorner, Qt::BottomDockWidgetArea);
				setCorner(Qt::BottomRightCorner, Qt::BottomDockWidgetArea);
				QMenu* File = BindText(menuBar()->addMenu(QString()), "File", "title");
				BindText(File->addAction(QString(), QKeySequence::Open, this, &FEditor::Open), "Open");
				BindText(File->addAction(QString(), QKeySequence::Save, this, [this]() { Save(false); }), "Save");
				BindText(File->addAction(QString(), QKeySequence::SaveAs, this, [this]() { Save(true); }), "SaveAs");
				QMenu* Edit = BindText(menuBar()->addMenu(QString()), "Edit", "title");
				QAction* Undo = BindText(Edit->addAction(QString(), QKeySequence::Undo, this,
				    [this]() { Finish(Session->Undo()); }), "Undo");
				Undo->setObjectName("Undo");
				QAction* Redo = BindText(Edit->addAction(QString(), QKeySequence::Redo, this,
				    [this]() { Finish(Session->Redo()); }), "Redo");
				Redo->setObjectName("Redo");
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
				QToolBar* Tools = BindText(addToolBar(QString()), "Tools", "windowTitle");
				Tools->setMovable(false);
				Tools->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
				QLabel* Brand = new QLabel("  GameEffectEngine   ");
				Brand->setObjectName("Brand");
				Tools->addWidget(Brand);
				Tools->addSeparator();
				Tools->addAction(Undo);
				Tools->addAction(Redo);
				Tools->addSeparator();
				BindText(Tools->addAction(MediaIcon(QStyle::SP_MediaSkipBackward), QString(),
				    this, [this]() { Step(-1); }), "Previous");
				Play = Tools->addAction(QString(), this, &FEditor::Toggle);
				Play->setShortcut(QKeySequence(Qt::Key_Space));
				BindText(Tools->addAction(MediaIcon(QStyle::SP_MediaSkipForward), QString(),
				    this, [this]() { Step(1); }), "Next");
				QWidget* Spacer = new QWidget;
				Spacer->setStyleSheet("background: transparent;");
				Spacer->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
				Tools->addWidget(Spacer);
				QLabel* Workspace = BindText(new QLabel, "Standard");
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
				QComboBox* Zoom = new QComboBox;
				for (int Percent : {50, 75, 100, 150, 200})
				{
					Zoom->addItem(QString::number(Percent) + "%", Percent);
				}
				Zoom->setCurrentIndex(2);
				connect(Zoom, &QComboBox::currentIndexChanged, this, [this, Zoom](int Index)
				{
					Canvas->SetZoom(Zoom->itemData(Index).toDouble() / 100.);
				});
				Footer->addWidget(Zoom);
				Footer->addStretch();
				Footer->addWidget(BindText(new QLabel, "Front"));
				Footer->addWidget(BindText(new QLabel, "Preview"));
				Layout->addLayout(Footer);
				Canvas->setMinimumSize(320, 200);
				setCentralWidget(Center);
				BuildProject();
				BuildControls();
				BuildTimeline();
				qApp->installEventFilter(this);
				UpdatePlay();
				Canvas->SetErrorText(Strings.Text("PreviewError"));
				connect(&Timer, &QTimer::timeout, this, [this]()
				{
					const double Seconds = std::fmod(Start + static_cast<double>(Clock.elapsed()) / 1000., Document().DurationSeconds);
					Cursor->setValue(qRound(Seconds * Cursor->maximum() / Document().DurationSeconds));
				});
				Cursor->setValue(4700);
				Refresh();
			}

		protected:
			bool eventFilter(QObject* Object, QEvent* Event) override
			{
				if (Event->type() == QEvent::InputMethod)
				{
					bComposing = !static_cast<QInputMethodEvent*>(Event)->preeditString().isEmpty();
				}
				if (PendingLanguage && (Event->type() == QEvent::InputMethod || Event->type() == QEvent::MouseButtonRelease))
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

			void ApplyLanguage()
			{
				if (!PendingLanguage || bComposing || QApplication::mouseButtons() != Qt::NoButton)
				{
					return;
				}
				Strings.Select(*PendingLanguage);
				PendingLanguage.reset();
				for (const FCaption& Entry : Captions)
				{
					Entry.Object->setProperty(Entry.Property, CaptionText(Entry.Object, Entry.Key));
				}
				UpdatePlay();
				UpdateLabels();
				UpdateProposal();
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
				Project->addStretch();
				QVBoxLayout* Library = new QVBoxLayout(Panel("Library", Qt::LeftDockWidgetArea, 220));
				Search->setObjectName("PresetSearch");
				Library->addWidget(BindText(Search, "Search", "placeholderText"));
				connect(Search, &QLineEdit::textChanged, this, &FEditor::FilterPresets);
				for (const FEffectLayer& Layer : Presets.Layers)
				{
					QPushButton* Add = new QPushButton;
					Add->setObjectName("Preset");
					const std::string& Id = Layer.LayerId.Value;
					if (Id == "sparks" || Id == "ring" || Id == "flash")
					{
						BindText(Add, Id == "sparks" ? "Sparks" : (Id == "ring" ? "Ring" : "Flash"));
					}
					else
					{
						Add->setText(QString::fromStdString(Layer.Name));
					}
					Add->setIcon(PresetIcon(Layer));
					Add->setIconSize(QSize(28, 28));
					PresetButtons.append(Add);
					Library->addWidget(Add);
					connect(Add, &QPushButton::clicked, this, [this, &Layer]()
					{
						ApplyCommand(FAdd{Layer});
					});
				}
				Library->addStretch();
				Library->addWidget(BindText(new QLabel, "PresetHint"));
			}

			void FilterPresets()
			{
				for (QPushButton* Button : PresetButtons)
				{
					Button->setVisible(Button->text().contains(Search->text(), Qt::CaseInsensitive));
				}
			}

			void BuildControls()
			{
				QWidget* Controls = Panel("Controls", Qt::RightDockWidgetArea, 282);
				QVBoxLayout* Layout = new QVBoxLayout(Controls);
				Layout->setContentsMargins(0, 0, 0, 0);
				QScrollArea* Scroll = new QScrollArea;
				Scroll->setFrameShape(QFrame::NoFrame);
				Scroll->setWidgetResizable(true);
				Layout->addWidget(Scroll);
				QWidget* Body = new QWidget;
				Scroll->setWidget(Body);
				QFormLayout* Form = new QFormLayout(Body);
				Form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
				Form->setVerticalSpacing(3);
				Form->setContentsMargins(7, 5, 7, 5);
				Form->addRow(BindText(new QLabel, "Layer"), Name);
				Form->addRow(BindText(Visible, "Visible"), BindText(Locked, "Lock"));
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
				Bind(Intensity, "surface.emission");
				Bind(Red, "surface.color.r");
				Bind(Green, "surface.color.g");
				Bind(Blue, "surface.color.b");
				QVBoxLayout* Assistant = new QVBoxLayout(Panel("Assistant", Qt::RightDockWidgetArea, 282));
				Assistant->setSpacing(4);
				Assistant->setContentsMargins(8, 4, 8, 6);
				Assistant->addWidget(BindText(new QLabel, "Offline"));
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
				Layout->addWidget(Rows);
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
					Status("EditError");
				}
				Refresh();
			}

			void UpdateLabels()
			{
				const FEffectDocument& Doc = Document();
				const QString Label = QString::fromStdString(Doc.Name);
				Title->setText("  " + Strings.Text("Composition") + "     /     " + Label);
				Title->setToolTip(Label.toHtmlEscaped());
				Info->setText(Label);
				Info->setToolTip(Label.toHtmlEscaped());
				Metadata->setText(Strings.Text("Metadata").arg(Doc.Resolution[0]).arg(Doc.Resolution[1])
				    .arg(Doc.FramesPerSecond).arg(Doc.DurationSeconds).arg(Doc.Layers.size()));
			}

			void Refresh()
			{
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
				int Selected = 0;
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
					Bar->setData(Qt::UserRole, Layer.StartTimeSeconds / Doc.DurationSeconds);
					Bar->setData(Qt::UserRole + 1, Layer.EndTimeSeconds / Doc.DurationSeconds);
					Bar->setData(Qt::UserRole + 2, Tint);
					QVariantList Keys;
					for (const FEffectTrack& Track : Layer.Tracks)
					{
						if (Track.TimeAxis == ETimeAxis::Seconds)
						{
							for (const FEffectKey& Key : Track.Keys)
							{
								Keys.append(Key.Time / Doc.DurationSeconds);
							}
						}
					}
					Bar->setData(Qt::UserRole + 3, Keys);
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
				UpdateProposal();
			}

			void UpdateProposal()
			{
				const bool bPending = Session->Candidate(false) != nullptr;
				Halve->setEnabled(Count->isEnabled() && Count->value() > 0 && !bPending);
				Accept->setEnabled(bPending);
				Discard->setEnabled(bPending);
				Halve->setVisible(!bPending);
				Compare->setVisible(bPending);
				Compare->setText(Strings.Text(bOriginal ? "Candidate" : "Compare"));
				Proposal->setText(bPending ? Strings.Text("Difference").arg(OriginalCount).arg(OriginalCount / 2)
				    : (Locked->isChecked() ? Strings.Text("Locked") : (Count->isEnabled() ? Name->text() : Strings.Text("Choose"))));
				Proposal->setToolTip(Proposal->text().toHtmlEscaped());
			}

			void Propose()
			{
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
				if (!bOriginal && Session->Candidate(false))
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
				Start = Time();
				Clock.start();
				Timer.start(16);
				UpdatePlay();
			}

			bool Save(bool bNew)
			{
				Stop();
				QString Path;
				if (bNew || bSample)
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
				bSample = false;
				Refresh();
				Status("Saved");
				return true;
			}

			bool CanLeave()
			{
				Stop();
				if (!Session->IsDirty())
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

			void Open()
			{
				if (!CanLeave())
				{
					return;
				}
				const QString Path = QFileDialog::getOpenFileName(this, Strings.Text("Open"), {}, "GameEffectEngine (*.json)");
				if (Path.isEmpty())
				{
					return;
				}
				std::expected<FLoadedDocument, FDocumentError> Next = LoadDocument(std::filesystem::path(Path.toStdWString()));
				if (!Next)
				{
					ShowFailure(this, Strings, Next.error());
					return;
				}
				for (const FEffectLayer& Layer : Next->Document.Layers)
				{
					if (!std::holds_alternative<FArcShape>(Layer.Shape) && !std::holds_alternative<FPlaneShape>(Layer.Shape))
					{
						QMessageBox::warning(this, Strings.Text("Open"), Strings.Text("Unsupported"));
						return;
					}
				}
				Session = std::make_unique<FEditSession>(std::move(*Next));
				bSample = false;
				Cursor->setValue(0);
				Refresh();
			}

			FLocalization& Strings;
			QList<FCaption> Captions;
			std::optional<bool> PendingLanguage;
			bool bComposing = false;
			bool bOriginal = false;
			std::uint32_t OriginalCount = 0;
			QString StatusKey;
			QLabel* Metadata = new QLabel;
			QLineEdit* Search = new QLineEdit;
			QList<QPushButton*> PresetButtons;
			QPushButton* Compare = new QPushButton;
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
			QCheckBox* Visible = new QCheckBox;
			QCheckBox* Locked = new QCheckBox;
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
			FBar* Bars = nullptr;
			FTimeRuler* Cursor = new FTimeRuler;
			QLabel* Stamp = new QLabel;
			QTimer Timer;
			QElapsedTimer Clock;
			double Start = 0;
		};
	}
	int Run()
	{
		FLocalization Strings;
		const QString File = QCoreApplication::applicationDirPath() + "/SolarBurst.gee.json";
		std::expected<FLoadedDocument, FDocumentError> Loaded = LoadDocument(std::filesystem::path(File.toStdWString()));
		if (!Loaded)
		{
			qCritical("%s", Loaded.error().Reason.c_str());
			if (QCoreApplication::arguments().contains("--smoke-test"))
			{
				return 2;
			}
			ShowFailure(nullptr, Strings, Loaded.error());
			return 2;
		}
		FEditor Window(std::move(*Loaded), Strings);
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
		QLabel#Workspace { color: #8fc6ff; border-bottom: 2px solid #8fc6ff; padding: 5px 20px; }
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
		QCheckBox::indicator:checked { background: #4598e5; border: 2px solid #aad9ff; }
		QCheckBox::indicator:unchecked { background: #191a1e; border: 1px solid #61646c; }
	)");
	return GEE::Editor::Run();
}
