#include "../../Source/Editor/Private/CurveEditor.h"
#include "Simulation.h"
#include "../../Source/Editor/Private/Localization.h"
#include <QTextStream>
#include <functional>
#include <cmath>
#include <QAction>
#include <QComboBox>
#include <QStyle>
#include <QStyleOptionComboBox>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QPainter>
#include <QDockWidget>
#include <QImage>
#include <QMouseEvent>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QPlainTextEdit>
#include <QListWidget>
#include <QMimeData>
#include <QByteArray>
#include <memory>
#include <QRadioButton>
#include <QDialog>
#include <QDir>
#include <QDialogButtonBox>
#include <QTableWidget>
#include <QTimer>
#include <QLabel>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QMenu>
#include <QSettings>
#include <QLineEdit>
#include <QWheelEvent>
#include <cmath>
#include <QInputMethodEvent>
#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QMainWindow>
#include <QMessageBox>
#include "../../Source/Editor/Private/MeshGeometry.h"
#include "../../Source/Editor/Private/Composition.h"
#include <QColor>
#include <utility>
#include <variant>
#include <QFontMetrics>
#include <QPixmap>
#include <QPushButton>
#include <QSlider>

namespace GEE::Editor
{
	// 寿命比のキーを持つプリセットに作品秒のキーを追加して、両方を含む層を動かす。
	static bool CheckTimeline(QMainWindow& Window, QTableWidget* Rows, QSlider* Seek, QAction* Undo, QCheckBox* Lock,
	                          const std::function<bool(const QString&)>& Capture)
	{
		QAction* Snap = Window.findChild<QAction*>("Snap");
		QComboBox* Attribute = Window.findChild<QComboBox*>("Attribute");
		QPushButton* Curve = Window.findChild<QPushButton*>("Curve");
		QComboBox* Workspace = Window.findChild<QComboBox*>("Workspace");
		QPushButton* Edit = Window.findChild<QPushButton*>("AnimationEdit");
		QWidget* Chart = Window.findChild<QWidget*>("AnimationCurve");
		QWidget* Nodes = Window.findChild<QWidget*>("NodeOverview");
		QWidget* Canvas = Window.findChild<QWidget*>("Viewport");
		QAction* English = Window.findChild<QAction*>("en-US");
		QAction* Japanese = Window.findChild<QAction*>("ja-JP");
		if (!Snap || !Attribute || !Curve || !Workspace || !Chart || !Edit || !Nodes || !Canvas || !English || !Japanese ||
		    Workspace->currentIndex() != 0)
		{
			return false;
		}
		const auto Scrub = [Seek](double Ratio)
		{
			const QPointF Point(Ratio * (Seek->width() - 1), 12.);
			QMouseEvent Press(QEvent::MouseButtonPress, Point, Seek->mapToGlobal(Point),
			                  Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
			QMouseEvent Release(QEvent::MouseButtonRelease, Point, Seek->mapToGlobal(Point),
			                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(Seek, &Press);
			QApplication::sendEvent(Seek, &Release);
		};
		Snap->setChecked(true);
		Scrub(.1);
		if (Seek->value() != 1000)
		{
			return false;
		}
		Attribute->setCurrentIndex(Attribute->findData("transform.position.x"));
		Workspace->setCurrentIndex(1);
		QApplication::processEvents();
		if (!Chart->isVisible() || !Rows->isColumnHidden(1) || !Edit->isEnabled() || !Canvas->isVisible())
		{
			return false;
		}
		for (double Seconds : {.25, .75})
		{
			QTimer::singleShot(0, &Window, [Seconds]()
			{
				QWidget* Dialog = QApplication::activeModalWidget();
				Dialog->findChild<QDoubleSpinBox*>("KeyTime")->setValue(Seconds);
				Dialog->findChild<QPushButton*>("ApplyKey")->click();
			});
			Edit->click();
		}
		const QString TitleBefore = Window.windowTitle();
		const QString Directory = QApplication::applicationDirPath();
		if (!Capture(Directory + "/WorkspaceAnimation.png"))
		{
			return false;
		}
		Workspace->setCurrentIndex(2);
		English->trigger();
		QApplication::processEvents();
		if (!Nodes->isVisible() || Canvas->isVisible() || Workspace->currentText() != "Nodes" ||
		    !Window.grab().save(Directory + "/WorkspaceNodes.png"))
		{
			return false;
		}
		Japanese->trigger();
		Workspace->setCurrentIndex(0);
		QApplication::processEvents();
		if (!Canvas->isVisible() || Nodes->isVisible() || Chart->isVisible() || Rows->isColumnHidden(1) ||
		    Rows->currentRow() != 0 || Rows->selectionModel()->selectedRows().size() != 1 ||
		    Seek->value() != 1000 || Window.windowTitle() != TitleBefore || Attribute->currentData().toString() != "transform.position.x")
		{
			return false;
		}
		// 後段でキーを2回のUndoだけで消せることも照合する。
		Scrub(.1);
		if (Seek->value() != 500)
		{
			return false;
		}
		Snap->setChecked(false);
		const auto Zoom = [Seek](int Delta)
		{
			const QPointF Point(.25 * (Seek->width() - 1), 12.);
			QWheelEvent Event(Point, Seek->mapToGlobal(Point), QPoint(), QPoint(0, Delta), Qt::NoButton,
			                  Qt::NoModifier, Qt::NoScrollPhase, false);
			QApplication::sendEvent(Seek, &Event);
		};
		Zoom(120);
		Scrub(.25);
		if (Seek->value() != 2500)
		{
			return false;
		}
		Scrub(.5);
		if (Seek->value() != 3750)
		{
			return false;
		}
		Zoom(-120);
		QLabel* Title = Window.findChild<QLabel*>("CompositionTitle");
		QPushButton* Halve = Window.findChild<QPushButton*>("Halve");
		QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
		if (!Title || !Halve || !Accept)
		{
			return false;
		}
		const auto Drag = [Rows, Title](double From, double To, bool bCancel)
		{
			const QRect Cell = Rows->visualRect(Rows->model()->index(0, 1));
			const auto Send = [Rows, Cell](QEvent::Type Type, double Ratio)
			{
				const QPointF Point(Cell.left() + (Cell.width() - 1) * Ratio, Cell.center().y());
				QMouseEvent Mouse(Type, Point, Rows->viewport()->mapToGlobal(Point),
				                  Type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
				                  Type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(Rows->viewport(), &Mouse);
			};
			Send(QEvent::MouseButtonPress, From);
			Send(QEvent::MouseMove, To);
			const QString DuringMove = Title->text();
			if (bCancel)
			{
				QKeyEvent Escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
				QApplication::sendEvent(Rows, &Escape);
			}
			else
			{
				Send(QEvent::MouseButtonRelease, To);
			}
			return DuringMove;
		};
		const auto Matches = [Rows](double Start, double End, double First, double Last)
		{
			const QTableWidgetItem* Bar = Rows->item(0, 1);
			if (!Bar)
			{
				return false;
			}
			const QVariantList Keys = Bar->data(Qt::UserRole + 3).toList();
			return Keys.size() == 2 && std::abs(Keys.front().toDouble() - First) < 1e-8 &&
			       std::abs(Keys.back().toDouble() - Last) < 1e-8 &&
			       std::abs(Bar->data(Qt::UserRole).toDouble() - Start) < 1e-8 &&
			       std::abs(Bar->data(Qt::UserRole + 1).toDouble() - End) < 1e-8;
		};
		Drag(.1, .2, true);
		Drag(.1, .05, false);
		Lock->click();
		Drag(.1, .2, false);
		Lock->click();
		if (!Matches(0., .2, .05, .15))
		{
			return false;
		}
		const QString OriginalTitle = Title->text();
		Halve->click();
		const QString CandidateTitle = Title->text();
		if (CandidateTitle == OriginalTitle || Drag(.1, .2, true) != OriginalTitle ||
		    Title->text() != CandidateTitle || !Accept->isEnabled())
		{
			return false;
		}
		Drag(.1, .2, false);
		if (Accept->isEnabled() || Title->text() != OriginalTitle || !Matches(.1, .3, .15, .25))
		{
			return false;
		}
		// 範囲を明確に超える移動は拒否し、0秒への復帰時の演算誤差だけを許容する。
		Drag(.2, .95, false);
		if (!Matches(.1, .3, .15, .25))
		{
			return false;
		}
		Drag(.2, .1 - 1e-15, false);
		if (!Matches(0., .2, .05, .15))
		{
			return false;
		}
		Undo->trigger();
		if (!Matches(.1, .3, .15, .25))
		{
			return false;
		}
		Drag(.101, .126, false);
		if (!Matches(.125, .3, .15, .25))
		{
			return false;
		}
		Undo->trigger();
		Undo->trigger();
		if (!Matches(0., .2, .05, .15))
		{
			return false;
		}
		Undo->trigger();
		Undo->trigger();
		Seek->setValue(0);
		return Rows->item(0, 1)->data(Qt::UserRole + 3).toList().empty();
	}

	int RunProposalTest(QMainWindow& Window, const QString& Directory, const std::function<QImage()>& Read);

	// 同じ描画先で、層内の深度、画像シートの時刻境界、描画予算を順に照合する。
	static int CheckPreview(FComposition& Preview, const std::function<QImage()>& Read)
	{
		using namespace Core;
		Preview.SetPerspective(false);
		Preview.ClearAssets();
		FEffectDocument Document;
		Document.DocumentId.Value = "preview";
		Document.Name = "表示確認";
		Document.Resolution = {640, 480};
		Document.DurationSeconds = 2;
		Document.FramesPerSecond = 60;
		FEffectLayer& Plane = Document.Layers.emplace_back();
		Plane.LayerId.Value = "plane";
		Plane.Name = "平面";
		Plane.bIsVisible = true;
		Plane.EndTimeSeconds = 2;
		Plane.Transform.Scale = {1, 1, 1};
		Plane.Shape = FPlaneShape{EFacing::Camera, 1};
		Plane.Emission = FRateEmission{2, FPointRegion{}, {1, 1}, {0, 0}, EDirection::Up, EEmissionSpace::World};
		Plane.Surface.Opacity = 0.5;
		Plane.Surface.Emission = 1;
		Plane.Tracks = {{"transform.position.z", ETimeAxis::Seconds, {{{"a"}, 0, 1}, {{"b"}, 0.5, 0}}},
		                {"surface.color.r", ETimeAxis::LifeRatio, {{{"a"}, 0, 0}, {{"b"}, 0.5, 1}}},
		                {"surface.color.b", ETimeAxis::LifeRatio, {{{"a"}, 0, 1}, {{"b"}, 0.5, 0}}}};
		const auto Render = [&](double Time)
		{
			Preview.SetDocument(Document);
			Preview.Seek(Time);
			return Read();
		};
		const QImage NearRed = Render(0.5);
		Plane.Tracks.front().Keys.front().Value = 0;
		const QImage EqualDepth = Render(0.5);
		if (NearRed.isNull() || EqualDepth.isNull())
		{
			return 221;
		}
		const QColor Foreground = NearRed.pixelColor(NearRed.rect().center());
		const QColor Equal = EqualDepth.pixelColor(EqualDepth.rect().center());
		if (Foreground.red() <= Foreground.blue() || Equal.blue() <= Equal.red())
		{
			return 222;
		}

		Plane.Tracks.clear();
		Plane.Emission = FSingleEmission{};
		Plane.Surface.Color = {1, 1, 1};
		Plane.Surface.ImageId = FAssetId{"cells"};
		Document.Assets.push_back({{"cells"}, "連番", EAssetKind::Image, "assets/cells.png"});
		QImage Cells(8, 1, QImage::Format_RGBA8888);
		Cells.fill(Qt::black);
		Cells.setPixelColor(5, 0, Qt::white);
		Preview.AddImage(*Plane.Surface.ImageId, Cells);
		Plane.Surface.Sheet = FSpriteSheet{8, 1, 0, 8, 50, true};
		const QImage Previous = Render(0.579999999);
		const QImage Boundary = Render(0.58);
		if (Previous.isNull() || Boundary.isNull() || Previous == Boundary || Render(0.580000001) != Boundary)
		{
			return 223;
		}
		Plane.Surface.Sheet->bLoop = false;
		if (Render(0.58) != Previous)
		{
			return 224;
		}

		// 平面を先に描いても、複製した線を先に描いても同じ超過表示に戻る。
		Plane.Surface.Sheet.reset();
		Plane.Surface.ImageId.reset();
		FEffectLayer Line = Plane;
		Line.LayerId.Value = "line";
		Line.Shape = FLineShape{ELineKind::Line, {{0, 0, 0}, {0.01, 0, 0}}, 0.001, {0, 1}, 100000};
		Document.Layers.push_back(Line);
		Render(0);
		const QImage LinesFirst = Read();
		std::swap(Document.Layers[0], Document.Layers[1]);
		Render(0);
		const QImage PlaneFirst = Read();
		std::get<FLineShape>(Document.Layers.front().Shape).Copies = 99999;
		const QImage WithinBudget = Render(0);
		std::swap(Document.Layers[0], Document.Layers[1]);
		const QImage Reversed = Render(0);
		return !LinesFirst.isNull() && PlaneFirst == LinesFirst && !WithinBudget.isNull() &&
		       WithinBudget != LinesFirst && !Reversed.isNull() && Reversed != LinesFirst ? 0 : 225;
	}

	// 火花を選択した状態で検索、プレビュー、保護、一括確定と取消を確認する。
	static bool CheckEditPresets(QMainWindow& Window, QSlider* Seek, QAction* Undo, QCheckBox* Lock,
	                             QTableWidget* Rows, QPushButton* Ring)
	{
		QLineEdit* Search = Window.findChild<QLineEdit*>("PresetSearch");
		QPushButton* Ice = Window.findChild<QPushButton*>("IcePalette");
		QPushButton* Fall = Window.findChild<QPushButton*>("FallMotion");
		QDoubleSpinBox* Red = Window.findChild<QDoubleSpinBox*>("Red");
		QDoubleSpinBox* Acceleration = Window.findChild<QDoubleSpinBox*>("motion.acceleration.y");
		QComboBox* Attribute = Window.findChild<QComboBox*>("Attribute");
		QPushButton* Curve = Window.findChild<QPushButton*>("Curve");
		if (!Search || !Ice || !Fall || !Red || !Acceleration || !Attribute || !Curve)
		{
			return false;
		}
		Search->setText("配色");
		if (Ice->isHidden() || !Fall->isHidden())
		{
			return false;
		}
		Window.findChild<QAction*>("en-US")->trigger();
		Search->setText("ice");
		if (Ice->isHidden() || !Fall->isHidden())
		{
			return false;
		}
		Search->clear();
		Window.findChild<QAction*>("ja-JP")->trigger();
		Seek->setValue(500);
		const auto TryPreset = [](QPushButton* Button, bool bApply)
		{
			bool bShown = false;
			QObject Lifetime;
			QTimer::singleShot(0, &Lifetime, [&]()
			{
				QDialog* Dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
				if (Dialog)
				{
					QPlainTextEdit* Changes = Dialog->findChild<QPlainTextEdit*>();
					bShown = Changes && Changes->toPlainText().contains("→");
					if (bApply)
					{
						bShown = bShown && Dialog->grab().save(QApplication::applicationDirPath() + "/PresetChanges.png");
						Dialog->accept();
					}
					else
					{
						Dialog->reject();
					}
				}
			});
			Button->click();
			return bShown;
		};
		QComboBox* Workspace = Window.findChild<QComboBox*>("Workspace");
		if (!Workspace)
		{
			return false;
		}
		Workspace->setCurrentIndex(2);
		if (!TryPreset(Ice, false) || Workspace->currentIndex() != 2 || Red->value() != 1.)
		{
			return false;
		}
		Workspace->setCurrentIndex(0);
		if (!TryPreset(Ice, true) || Red->value() != .12)
		{
			return false;
		}
		Undo->trigger();
		if (Red->value() != 1. || !TryPreset(Fall, true) || Acceleration->value() != -9.8)
		{
			return false;
		}
		Undo->trigger();
		Lock->click();
		const bool bLocked = Lock->isChecked() && !TryPreset(Ice, false);
		Lock->click();
		Attribute->setCurrentIndex(Attribute->findData("surface.color.b"));
		QTimer::singleShot(0, &Window, []()
		{
			QWidget* Dialog = QApplication::activeModalWidget();
			Dialog->findChild<QPushButton*>("ApplyKey")->click();
		});
		Curve->click();
		Ring->click();
		Rows->selectionModel()->select(Rows->model()->index(1, 0),
		    QItemSelectionModel::Select | QItemSelectionModel::Rows);
		QLineEdit* Common = Window.findChild<QLineEdit*>("common.surface.color.r");
		if (!Common || Rows->selectionModel()->selectedRows().size() != 2 ||
		    TryPreset(Ice, false) || Common->text() != "1")
		{
			return false;
		}
		Undo->trigger();
		Undo->trigger();
		Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		Ring->click();
		Rows->selectionModel()->select(Rows->model()->index(1, 0),
		    QItemSelectionModel::Select | QItemSelectionModel::Rows);
		if (!TryPreset(Ice, true) || Common->text() != "0.12")
		{
			return false;
		}
		Undo->trigger();
		if (Common->text() != "1")
		{
			return false;
		}
		Undo->trigger();
		Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
		Seek->setValue(0);
		return bLocked && Rows->rowCount() == 1 && Acceleration->value() == 0.;
	}

	// CIで実際の入力部品を操作し、単体テストでは見えない接続ミスを検出する。
	int RunSmokeTest(QMainWindow& Window)
	{
		Window.resize(1440, 900);
		QApplication::processEvents();
		QDoubleSpinBox* Count = Window.findChild<QDoubleSpinBox*>("BurstCount");
		QSlider* Seek = Window.findChild<QSlider*>("Seek");
		QAction* Undo = Window.findChild<QAction*>("Undo");
		QAction* Redo = Window.findChild<QAction*>("Redo");
		QCheckBox* Lock = Window.findChild<QCheckBox*>("Lock");
		QPushButton* Halve = Window.findChild<QPushButton*>("Halve");
		QPushButton* Accept = Window.findChild<QPushButton*>("Accept");
		QAction* New = Window.findChild<QAction*>("NewProject");
		QAction* Sample = Window.findChild<QAction*>("SampleProject");
		QAction* Save = Window.findChild<QAction*>("SaveProject");
		QWidget* Home = Window.findChild<QWidget*>("StartPage");
		QTableWidget* Rows = Window.findChild<QTableWidget*>();
		if (!Count || !Seek || !Undo || !Redo || !Lock || !Halve || !Accept || !New || !Sample || !Save ||
		    !Home || !Home->isVisible() || !Rows || Rows->rowCount() || Seek->value() || Save->isEnabled())
		{
			return 3;
		}
		QWidget* Canvas = Window.findChild<QWidget*>("Viewport");
		QAction* Selected = Window.findChild<QAction*>("Api" + QSettings().value("PreviewApi").toString());
		const QString ExpectedApi = QApplication::arguments().contains("--gpu") ? QApplication::arguments().last() : QString("D3D12");
		if (!Canvas || Window.findChild<QAction*>("ApiCPU") || !Selected || !Selected->isChecked() ||
		    Selected->objectName() != "Api" + ExpectedApi)
		{
			return 65;
		}
		const auto Read = [Canvas]()
		{
			Canvas->setProperty("PreviewImage", QVariant());
			Canvas->setProperty("ReadPreview", true);
			Canvas->repaint();
			QApplication::processEvents();
			Canvas->setProperty("ReadPreview", false);
			return Canvas->property("PreviewImage").value<QImage>();
		};
		// ネイティブ表示先は QWidget の画像に含まれないため、実際の描画結果を重ねる。
		const auto Capture = [&](const QString& Path)
		{
			QPixmap Shot = Window.grab();
			const QImage Image = Read();
			if (Image.isNull())
			{
				return false;
			}
			QPainter Painter(&Shot);
			Painter.drawImage(QRect(Canvas->mapTo(&Window, QPoint()), Canvas->size()), Image);
			Painter.end();
			return Shot.save(Path);
		};
		const bool bSaveLayout = QApplication::arguments().contains("--layout-save");
		if (bSaveLayout || QApplication::arguments().contains("--layout-restore"))
		{
			QDockWidget* Controls = Window.findChild<QDockWidget*>("Controls");
			QDockWidget* Timeline = Window.findChild<QDockWidget*>("Timeline");
			QAction* Reset = Window.findChild<QAction*>("ResetLayout");
			if (!Controls || !Timeline || !Reset || Controls->isVisible() || Timeline->isVisible())
			{
				return 60;
			}
			Sample->trigger();
			QApplication::processEvents();
			if (bSaveLayout)
			{
				Window.addDockWidget(Qt::LeftDockWidgetArea, Controls);
				Timeline->hide();
				return Window.close() ? 0 : 61;
			}
			if (Window.dockWidgetArea(Controls) != Qt::LeftDockWidgetArea || !Timeline->isHidden())
			{
				return 62;
			}
			Seek->setValue(4700);
			const double Original = Count->value();
			const int Row = Rows->currentRow();
			const QString Title = Window.windowTitle();
			Count->setValue(Original == 4 ? 5 : 4);
			Controls->setFloating(true);
			Controls->close();
			Undo->trigger();
			Reset->trigger();
			QApplication::processEvents();
			if (!Timeline->isVisible() || !Controls->isVisible() || Controls->isFloating() ||
			    Window.dockWidgetArea(Controls) != Qt::RightDockWidgetArea || Seek->value() != 4700 ||
			    Rows->currentRow() != Row || Count->value() != Original || Window.windowTitle() != Title)
			{
				return 63;
			}
			Redo->trigger();
			return Count->value() == (Original == 4 ? 5 : 4) ? 0 : 64;
		}
		if (QApplication::arguments().contains("--materials"))
		{
			QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
			const QString Api = QApplication::arguments().last();
			const QString Directory = QApplication::applicationDirPath();
			const bool bReload = QApplication::arguments().contains("--reload");
			const bool bCrossApi = QApplication::arguments().contains("--cross-api");
			const QString Root = bCrossApi ? Directory + "/CrossApi/" : Directory + (bReload ? "/Moved-" : "/Input-") + Api + "/";
			QAction* Open = Window.findChild<QAction*>("OpenProject");
			QPushButton* Reload = Window.findChild<QPushButton*>("ReloadAssets");
			QDoubleSpinBox* Speed = Window.findChild<QDoubleSpinBox*>("surface.sheet.fps");
			QDoubleSpinBox* Columns = Window.findChild<QDoubleSpinBox*>("surface.sheet.columns");
			QDoubleSpinBox* Opacity = Window.findChild<QDoubleSpinBox*>("surface.opacity");
			QDoubleSpinBox* Scroll = Window.findChild<QDoubleSpinBox*>("surface.uvSpeed.x");
			QComboBox* Mask = Window.findChild<QComboBox*>("Mask");
			QComboBox* Noise = Window.findChild<QComboBox*>("Noise");
			if (!Open || !Reload || !Speed || !Columns || !Opacity || !Scroll || !Mask || !Noise)
			{
				return 170;
			}
			const auto Choose = [&Window](const QString& File)
			{
				QTimer::singleShot(0, &Window, [File]()
				{
					if (QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
					{
						Dialog->selectFile(File);
						static_cast<QDialog*>(Dialog)->accept();
					}
				});
			};
			const auto CheckFrame = [&](const QString& Name, const QImage& Image)
			{
				const QString File = Directory + "/" + Name + "-" + Api + ".png";
				if (Image.isNull())
				{
					return false;
				}
				return bReload ? Image == QImage(File).convertToFormat(QImage::Format_RGBA8888) : Image.save(File);
			};
			Choose(Root + "Explosion/Explosion.gee.json");
			Open->trigger();
			QApplication::processEvents();
			Seek->setValue(2100);
			const QImage Initial = Read();
			if (Initial.isNull() || Rows->rowCount() != 3 || Speed->value() != (bReload || bCrossApi ? 4 : 8))
			{
				return 171;
			}
			if (!bReload && !bCrossApi)
			{
				Columns->setValue(3);
				if (Columns->value() != 4)
				{
					return 172;
				}
				Speed->setValue(4);
				if (Read() == Initial)
				{
					return 173;
				}
				Rows->setCurrentCell(1, 0);
				Count->setValue(36);
				Rows->setCurrentCell(2, 0);
				const QImage BeforeMask = Read();
				Mask->setCurrentIndex(0);
				Mask->activated(0);
				if (Read() == BeforeMask)
				{
					return 174;
				}
				Undo->trigger();
				if (Read() != BeforeMask)
				{
					return 175;
				}
				Opacity->setValue(.4);
				Save->trigger();
			}
			Rows->setCurrentCell(1, 0);
			if (Count->value() != 36)
			{
				return 176;
			}
			Rows->setCurrentCell(2, 0);
			if (bCrossApi)
			{
				// 別APIで煙を変更して保存し、元のAPIで値と参照を確認してから同条件の画像に戻す。
				QComboBox* Image = Window.findChild<QComboBox*>("Image");
				if (!Image || Image->currentData().toString() != "plume" || Mask->currentData().toString() != "fade" ||
				    Speed->value() != 5 || Opacity->value() != (bReload ? .6 : .4))
				{
					return 236;
				}
				Opacity->setValue(bReload ? .4 : .6);
				const QImage Edited = Read();
				if (Edited.isNull() || Edited == Initial)
				{
					return 237;
				}
				if (bReload)
				{
					return CheckFrame("Explosion", Edited) ? 0 : 238;
				}
				Save->trigger();
				return Window.windowTitle().contains('*') ? 239 : 0;
			}
			if (Opacity->value() != .4 || Speed->value() != 5 || !CheckFrame("Explosion", Read()))
			{
				return 177;
			}
			Choose(Root + "Barrier/Barrier.gee.json");
			Open->trigger();
			QApplication::processEvents();
			Seek->setValue(2950);
			const QImage Barrier = Read();
			if (Rows->rowCount() != 2 || Noise->currentIndex() <= 0 || !CheckFrame("Barrier", Barrier))
			{
				return 178;
			}
			// 作品を開き直した一覧から表示名と種類で絞り、実際のドラッグデータを割当欄に渡す。
			QListWidget* Assets = Window.findChild<QListWidget*>("Assets");
			QLineEdit* SearchAssets = Window.findChild<QLineEdit*>("AssetSearch");
			QComboBox* Kind = Window.findChild<QComboBox*>("AssetKind");
			if (!Assets || Assets->count() != 3 || !SearchAssets || !Kind)
			{
				return 211;
			}
			SearchAssets->setText("oIs");
			if (!Assets->item(0)->isHidden() || Assets->item(1)->isHidden() || !Assets->item(2)->isHidden())
			{
				return 212;
			}
			Kind->setCurrentIndex(2);
			if (!Assets->item(1)->isHidden())
			{
				return 213;
			}
			SearchAssets->clear();
			if (Assets->item(2)->isHidden() || !Assets->item(0)->isHidden())
			{
				return 214;
			}
			Kind->setCurrentIndex(0);
			const auto DropMask = [Assets, Mask](int Row, bool bOtherProject = false)
			{
				const std::unique_ptr<QMimeData> Data(Assets->model()->mimeData({Assets->model()->index(Row, 0)}));
				if (!Data)
				{
					return false;
				}
				if (bOtherProject)
				{
					// IDと種類が同じでも、別の作品で作成したドラッグなら受け付けない。
					const QString Format = Data->formats().front();
					const QByteArray Id = Assets->item(Row)->data(Qt::UserRole).toByteArray();
					const QByteArray Payload = Data->data(Format);
					Data->setData(Format, QByteArray(Payload.size() - Id.size(), 'x') + Id);
				}
				const QPointF Center = Mask->rect().center();
				QDragEnterEvent Enter(Center, Qt::CopyAction, Data.get(), Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(Mask, &Enter);
				if (!Enter.isAccepted())
				{
					return false;
				}
				QDropEvent Drop(Center, Qt::CopyAction, Data.get(), Qt::LeftButton, Qt::NoModifier);
				QApplication::sendEvent(Mask, &Drop);
				return Drop.isAccepted();
			};
			if (DropMask(2) || DropMask(1, true) || Mask->currentIndex() != 0)
			{
				return 215;
			}
			Lock->click();
			if (DropMask(1) || Mask->currentIndex() != 0)
			{
				return 216;
			}
			Lock->click();
			if (!DropMask(1) || Mask->currentData().toString() != "noise")
			{
				return 217;
			}
			Undo->trigger();
			if (Mask->currentIndex() != 0 || Read() != Barrier)
			{
				return 218;
			}
			Scroll->setValue(0);
			if (Read() == Barrier)
			{
				return 179;
			}
			Undo->trigger();
			Noise->setCurrentIndex(0);
			Noise->activated(0);
			// 閾値にキーが残る間は溶解を解除できない。
			if (Noise->currentIndex() <= 0 || Read() != Barrier)
			{
				return 180;
			}
			const QString MeshFile = Root + "Barrier/assets/shard.obj";
			if (ReadMesh(MeshFile).size() != 12)
			{
				return 181;
			}
			Rows->setCurrentCell(1, 0);
			Opacity->setValue(0);
			const QImage WithoutMesh = Read();
			Undo->trigger();
			if (WithoutMesh.isNull() || WithoutMesh == Barrier || Read() != Barrier ||
			    !QFile::rename(MeshFile, MeshFile + ".missing"))
			{
				return 182;
			}
			bool bWarned = false;
			const auto CheckMissingMesh = [&bWarned]()
			{
				if (QMessageBox* Box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
				{
					bWarned = Box->text().contains("shard.obj") && Box->text().contains("破片");
					Box->accept();
				}
			};
			// 上書きは欠損した既存参照を維持し、素材を手動で再読込する前にも警告する。
			QTimer::singleShot(0, &Window, CheckMissingMesh);
			Save->trigger();
			QApplication::processEvents();
			if (!bWarned || Window.windowTitle().contains('*'))
			{
				return 195;
			}
			bWarned = false;
			QTimer::singleShot(0, &Window, CheckMissingMesh);
			Reload->click();
			QApplication::processEvents();
			if (!bWarned || Read() != WithoutMesh || !QFile::rename(MeshFile + ".missing", MeshFile))
			{
				return 183;
			}
			Reload->click();
			if (Read() != Barrier)
			{
				return 184;
			}
			QPushButton* Import = Window.findChild<QPushButton*>("ImportMesh");
			if (!Import)
			{
				return 185;
			}
			Choose(MeshFile);
			Import->click();
			const QImage WithImport = Read();
			if (Rows->rowCount() != 3 || Assets->count() != 4 || WithImport.isNull() || WithImport == Barrier)
			{
				return 186;
			}
			// 保存前の新規素材が欠けても、元の球面と破片はそのまま描画する。
			const QString Imported = Window.findChild<QComboBox*>("Mesh")->currentData(Qt::ToolTipRole).toString();
			if (!Imported.startsWith("assets/mesh-"))
			{
				return 191;
			}
			const QString Copy = Root + "Barrier/" + Imported;
			if (!QFile::rename(Copy, Copy + ".missing"))
			{
				return 192;
			}
			bWarned = false;
			QTimer::singleShot(0, &Window, [&bWarned, Imported]()
			{
				if (QMessageBox* Box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
				{
					bWarned = Box->text().contains(Imported) && Box->text().contains("shard.obj");
					Box->accept();
				}
			});
			Reload->click();
			if (!bWarned || Read() != Barrier || !QFile::rename(Copy + ".missing", Copy))
			{
				return 193;
			}
			Reload->click();
			if (Read() != WithImport)
			{
				return 194;
			}
			Undo->trigger();
			return Rows->rowCount() == 2 && Assets->count() == 3 && Read() == Barrier ? 0 : 187;
		}
		if (QApplication::arguments().contains("--gpu") && !QApplication::arguments().contains("--matrix"))
		{
			Sample->trigger();
			Seek->setValue(4700);
			QApplication::processEvents();
			QWidget* View = Window.findChild<QWidget*>("Viewport");
			QRadioButton* Front = Window.findChild<QRadioButton*>("Front");
			QRadioButton* Perspective = Window.findChild<QRadioButton*>("Perspective");
			QCheckBox* Grid = Window.findChild<QCheckBox*>("Grid");
			QAction* NextApi = Window.findChild<QAction*>(Selected->objectName() == "ApiD3D12" ? "ApiVulkan" : "ApiD3D12");
			QDockWidget* Dock = Window.findChild<QDockWidget*>();
			if (!View || !Perspective || !Front || !Grid || !NextApi || !Dock || !Perspective->isChecked())
			{
				return 40;
			}
			if (QApplication::arguments().contains("--missing-shader"))
			{
				View->repaint();
				QApplication::processEvents();
				NextApi->trigger();
				return View->property("RenderStatus").toInt() == 3 &&
				    QSettings().value("PreviewApi").toString() == NextApi->objectName().mid(3) && Count->isEnabled() ? 0 : 52;
			}
			Grid->setChecked(false);
			const QImage Before = Read();
			if (Before.isNull() || Before.size() != View->size() * View->devicePixelRatioF())
			{
				return 41 + View->property("RenderStatus").toInt();
			}
			if (QApplication::arguments().contains("--scaled") && View->devicePixelRatioF() < 1.49)
			{
				return 66;
			}
			const QString Api = QApplication::arguments().last();
			if (!Before.save(QApplication::applicationDirPath() + "/" + Api + ".png"))
			{
				return 46;
			}
			if (View->property("GpuAdapter").toString().isEmpty())
			{
				return 53;
			}
			Window.showMinimized();
			QApplication::processEvents();
			Window.showNormal();
			QApplication::processEvents();
			if (Read() != Before)
			{
				return 54;
			}
			const double Original = Count->value();
			Count->setValue(4);
			QApplication::processEvents();
			const QImage After = Read();
			if (After.isNull() || After == Before)
			{
				return 47;
			}
			Undo->trigger();
			if (Count->value() != Original || Read() != Before)
			{
				return 48;
			}
			Front->click();
			const QImage Flat = Read();
			if (Flat.isNull() || Flat == Before)
			{
				return 49;
			}
			Perspective->click();
			Dock->setFloating(true);
			Dock->hide();
			QApplication::processEvents();
			Dock->setFloating(false);
			Dock->show();
			QApplication::sync();
			QApplication::processEvents();
			// Dock再配置後の実寸から広げ、最小寸法や復帰時の作業領域に依存しないようにする。
			const QSize ReattachedSize = View->size();
			Window.resize(Window.size() + QSize(160, 96));
			QApplication::sync();
			QApplication::processEvents();
			const QImage Resized = Read();
			if (Resized.isNull())
			{
				return 110 + View->property("RenderStatus").toInt();
			}
			if (Resized.size() == Before.size() || View->size() == ReattachedSize)
			{
				return 50;
			}
			if (Resized.size() != View->size() * View->devicePixelRatioF())
			{
				return 115;
			}
			// 同じ帯の両端を保ったまま揺れだけを加え、各表示先から実際の画素を読み戻す。
			const QList<QPushButton*> Spatial = Window.findChildren<QPushButton*>("SpatialPreset");
			QDoubleSpinBox* Jitter = Window.findChild<QDoubleSpinBox*>("shape.source.jitter");
			if (Spatial.size() != 4 || !Jitter)
			{
				return 150;
			}
			Seek->setValue(0);
			Spatial[2]->click();
			const QImage Beam = Read();
			Jitter->setValue(.22);
			const QImage Bolt = Read();
			Undo->trigger();
			if (Beam.isNull() || Bolt.isNull() || Bolt == Beam || Read() != Beam ||
			    !Bolt.save(QApplication::applicationDirPath() + "/Beam-" + Api + ".png"))
			{
				return 151;
			}
			Undo->trigger();
			Seek->setValue(4700);
			const int PreviewResult = CheckPreview(*static_cast<FComposition*>(Canvas), Read);
			if (PreviewResult)
			{
				return PreviewResult;
			}
			NextApi->trigger();
			return QSettings().value("PreviewApi").toString() == NextApi->objectName().mid(3) && Seek->value() == 4700 ? 0 : 51;
		}
		QDoubleSpinBox* Scale = Window.findChild<QDoubleSpinBox*>("ScaleX");
		QDoubleSpinBox* Red = Window.findChild<QDoubleSpinBox*>("Red");
		const QString Reference = QApplication::applicationDirPath() + "/Reference.png";
		if (!Scale || !Red)
		{
			return 67;
		}
		const bool bSaveEffects = QApplication::arguments().contains("--effects-save");
		const bool bLoadArea = QApplication::arguments().contains("--area-load");
		const bool bLoadEffects = QApplication::arguments().contains("--effects-load");
		const bool bSaveWork = QApplication::arguments().contains("--work-save");
		const bool bLoadWork = QApplication::arguments().contains("--work-load");
		const bool bSpatial = QApplication::arguments().contains("--spatial");
		const bool bReload = QApplication::arguments().contains("--spatial-load");
		const QString SpatialRoot = QApplication::applicationDirPath() + "/Spatial";
		const QString CombinedPath = SpatialRoot + "/Before.png";
		if (bSaveWork || bLoadWork || bSaveEffects || bLoadEffects || bLoadArea || bSpatial || bReload)
		{
			// ドック寸法に依存せず、同じ投影条件で保存前後の全画素を照合する。
			Canvas->setFixedSize(480, 270);
		}
		if (bLoadWork || bLoadEffects || bLoadArea || bReload)
		{
			QMenu* Menu = Window.findChild<QMenu*>("RecentMenu");
			if (!Menu || Menu->actions().size() != (bLoadArea ? 2 : 1))
			{
				return 68;
			}
			Menu->actions().first()->trigger();
			if (bReload)
			{
				Seek->setValue(600);
				QApplication::processEvents();
				const QImage Expected(CombinedPath);
				return Rows->rowCount() == 8 && !Expected.isNull() && Read() == Expected.convertToFormat(QImage::Format_RGBA8888) &&
				    Window.close() ? 0 : 175;
			}
			Seek->setValue(500);
			QApplication::processEvents();
			if (bLoadArea)
			{
				const QImage Expected(Reference);
				QComboBox* Image = Window.findChild<QComboBox*>("Image");
				if (Expected.isNull() || !Image || Rows->rowCount() != 6 || Read() != Expected.convertToFormat(QImage::Format_RGBA8888))
				{
					return 100;
				}
				Rows->setCurrentCell(1, 0);
				if (Image->currentIndex() != 1)
				{
					return 101;
				}
				Rows->setCurrentCell(3, 0);
				if (Window.findChild<QDoubleSpinBox*>("shape.angle")->value() != 120 ||
				    Window.findChild<QDoubleSpinBox*>("transform.rotation.x")->value() != -90)
				{
					return 102;
				}
				QFile Report(QApplication::applicationDirPath() + "/M4.txt");
				if (!Report.open(QIODevice::ReadOnly))
				{
					return 120;
				}
				const QByteArray Results = Report.readAll();
				if (!Window.close())
				{
					return 103;
				}
				// 再起動後の画像照合まで済ませてから失敗項目を返す。
				return Results.contains("FAIL") ? 121 : 0;
			}
			if (bLoadEffects)
			{
				const QImage Expected(Reference);
				QDoubleSpinBox* Radius = Window.findChild<QDoubleSpinBox*>("shape.radius");
				QDoubleSpinBox* Start = Window.findChild<QDoubleSpinBox*>("start");
				QDoubleSpinBox* Angle = Window.findChild<QDoubleSpinBox*>("shape.angle");
				QPushButton* Compare = Window.findChild<QPushButton*>("Compare");
				QPushButton* Discard = Window.findChild<QPushButton*>("Discard");
				QPushButton* Curve = Window.findChild<QPushButton*>("Curve");
				QAction* Duplicate = Window.findChild<QAction*>("Duplicate");
				QAction* Remove = Window.findChild<QAction*>("Remove");
				const QList<QPushButton*> Library = Window.findChildren<QPushButton*>("Preset");
				if (Rows->rowCount() != 3 || Count->value() != 24 || !Radius || !Start || !Angle || !Compare ||
				    !Discard || !Curve || !Duplicate || !Remove || Library.size() < 8 || Expected.isNull() ||
				    Read() != Expected.convertToFormat(QImage::Format_RGBA8888))
				{
					return 82;
				}
				Rows->setCurrentCell(1, 0);
				Lock->click();
				const double RingRadius = Radius->value();
				const double RingTime = Start->value();
				if (Remove->isEnabled() || Radius->isEnabled())
				{
					return 83;
				}
				Rows->setCurrentCell(0, 0);
				Rows->selectionModel()->select(Rows->model()->index(1, 0),
				    QItemSelectionModel::Select | QItemSelectionModel::Rows);
				QLineEdit* Common = Window.findChild<QLineEdit*>("common.surface.opacity");
				if (!Common || Common->isEnabled() || Remove->isEnabled() || Halve->isEnabled())
				{
					return 105;
				}
				Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
				Rows->selectionModel()->select(Rows->model()->index(2, 0),
				    QItemSelectionModel::Select | QItemSelectionModel::Rows);
				if (!Common->isEnabled())
				{
					return 106;
				}
				Common->setText("0.25");
				Common->setModified(true);
				Common->editingFinished();
				if (Common->text() != "0.25" || Rows->selectionModel()->selectedRows().size() != 2)
				{
					return 107;
				}
				Undo->trigger();
				Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
				const QImage Original = Read();
				Halve->click();
				const QImage Candidate = Read();
				Compare->click();
				if (Original.isNull() || Candidate.isNull() || Candidate == Original || Read() != Original)
				{
					return 84;
				}
				Discard->click();
				if (Count->value() != 24 || Accept->isEnabled() || Read() != Original)
				{
					return 85;
				}
				Halve->click();
				Count->setValue(20);
				if (Accept->isEnabled() || Count->value() != 20)
				{
					return 86;
				}
				Undo->trigger();
				Halve->click();
				Accept->click();
				if (Count->value() != 12 || Read() != Candidate)
				{
					return 87;
				}
				Undo->trigger();
				if (Count->value() != 24 || Read() != Original)
				{
					return 88;
				}
				Redo->trigger();
				Rows->setCurrentCell(1, 0);
				if (!Lock->isChecked() || Radius->value() != RingRadius || Start->value() != RingTime)
				{
					return 89;
				}
				Library[3]->click();
				const QImage Quarter = Read();
				Angle->setValue(120);
				const QImage Third = Read();
				if (Quarter.isNull() || Third.isNull() || Third == Quarter || Angle->value() != 120)
				{
					return 90;
				}
				Duplicate->trigger();
				Remove->trigger();
				if (Rows->rowCount() != 4 || Rows->currentRow() >= 0)
				{
					return 91;
				}
				Rows->setCurrentCell(1, 0);
				QTimer::singleShot(0, &Window, []()
				{
					QDialog* Dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
					if (Dialog)
					{
						Dialog->findChild<QDoubleSpinBox*>("KeyValue")->setValue(.2);
						Dialog->findChild<QComboBox*>("Interpolation")->setCurrentIndex(2);
						Dialog->findChild<QPushButton*>("ApplyKey")->click();
					}
				});
				Curve->click();
				if (Read() == Third)
				{
					return 92;
				}
				QString Results;
				QTextStream Log(&Results);
				const auto Check = [&](const QString& Name, bool bPassed)
				{
					Log << Name << (bPassed ? " PASS\n" : " FAIL\n");
				};
				// 無変更の確定後も一度の Undo でキー追加前に戻る。
				QTimer::singleShot(0, &Window, []()
				{
					QApplication::activeModalWidget()->findChild<QPushButton*>("ApplyKey")->click();
				});
				Curve->click();
				Undo->trigger();
				const bool bSingleUndo = Read() == Third;
				Check("SingleUndo", bSingleUndo);
				if (!bSingleUndo)
				{
					Undo->trigger();
				}
				// 表示桁数より精密なキーを使い、確定した命令の全フィールドを照合する。
				using namespace Core;
				using namespace Editing;
				FLocalization Strings;
				FEffectLayer Layer;
				Layer.LayerId.Value = "sample";
				FEffectKey OriginalKey{{"a"}, 0., .123456789123, EInterpolationMode::Bezier, {}};
				OriginalKey.Handles.emplace()[0] = {.25, .9123456789};
				(*OriginalKey.Handles)[1] = {.75, 1.};
				Layer.Tracks.push_back({"surface.opacity", ETimeAxis::Seconds,
				    {OriginalKey, FEffectKey{{"b"}, 1., 1., EInterpolationMode::Linear, {}}}});
				const FProperty Property{"surface.opacity", "ratio", FValue{1.}, 0., 1.};
				for (int Case = 0; Case < 7; ++Case)
				{
					QTimer::singleShot(0, &Window, [Case]()
					{
						QWidget* Dialog = QApplication::activeModalWidget();
						if (Case == 1)
						{
							Dialog->findChild<QComboBox*>("KeySelection")->setCurrentIndex(1);
						}
						if (Case == 2 || Case == 4)
						{
							Dialog->findChild<QDoubleSpinBox*>("KeyValue")->setValue(.5);
						}
						if (Case == 6)
						{
							Dialog->findChild<QComboBox*>("Interpolation")->setCurrentIndex(static_cast<int>(EInterpolationMode::Hold));
						}
						if (Case >= 3)
						{
							Dialog->findChild<QDoubleSpinBox*>("KeyTime")->setValue(Case >= 5 ? .5 : 1.5);
						}
						Dialog->findChild<QPushButton*>("ApplyKey")->click();
					});
					const std::optional<FCommand> Command = EditCurve(&Window, Strings, Layer, Property, "Opacity", 0., 2.);
					FEffectKey Wanted = OriginalKey;
					if (Case == 2)
					{
						Wanted.Value = .5;
					}
					const FPutKey* Put = Command ? std::get_if<FPutKey>(&*Command) : nullptr;
					if (Case >= 5)
					{
						if (Case == 6)
						{
							Check("EnteredInterpolation", Put && Put->Key.Interpolation == EInterpolationMode::Hold && !Put->Key.Handles);
						}
						const double ExpectedValue = Simulation::Interpolate(Layer.Tracks.front().Keys, .5);
						Check("InterpolatedValue", Put && Put->Key.Time == .5 && std::abs(Put->Key.Value - ExpectedValue) < 1e-9);
						continue;
					}
					if (Case >= 3)
					{
						Check(Case == 3 ? "NewKeyValue" : "EnteredValue",
						      Put && Put->Key.Time == 1.5 && Put->Key.Value == (Case == 3 ? 1. : .5));
						continue;
					}
					if (Put)
					{
						Log << "mode=" << static_cast<int>(Put->Key.Interpolation) << " handles="
						    << Put->Key.Handles.has_value() << " value=" << QString::number(Put->Key.Value, 'g', 16) << " ";
					}
					Check(Case == 0 ? "SameTime" : Case == 1 ? "Precision" : "ValueOnly",
					      Put ? Put->Key == Wanted : !Command && Case != 2);
				}
				if (Read() != Third)
				{
					return 93;
				}
				Library[4]->click();
				const QImage Arcs = Read();
				Window.findChild<QDoubleSpinBox*>("shape.copies")->setValue(1);
				if (Arcs.isNull() || Arcs == Read())
				{
					return 94;
				}
				Undo->trigger();
				if (Read() != Arcs || !Capture(QApplication::applicationDirPath() + "/Area.png"))
				{
					return 96;
				}
				Library[5]->click();
				QPushButton* Import = Window.findChild<QPushButton*>("Import");
				QComboBox* Image = Window.findChild<QComboBox*>("Image");
				const QImage Blank = Read();
				QTemporaryDir Input;
				const QString File = Input.filePath("test.png");
				QImage Texture(4, 4, QImage::Format_RGBA8888);
				Texture.fill(QColor("#2571e4"));
				if (!Input.isValid() || !Import || !Image || Blank.isNull() || !Texture.save(File))
				{
					return 97;
				}
				QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
				QTimer::singleShot(0, &Window, [File]()
				{
					QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
					if (Dialog)
					{
						Dialog->selectFile(File);
						static_cast<QDialog*>(Dialog)->accept();
					}
				});
				Import->click();
				const QImage Textured = Read();
				if (Textured.isNull() || Textured == Blank || Image->currentIndex() != 1)
				{
					return 98;
				}
				Undo->trigger();
				if (Image->count() != 1 || Read() != Blank)
				{
					return 99;
				}
				Redo->trigger();
				if (Read() != Textured)
				{
					return 95;
				}
				Undo->trigger();
				const QString Root = QApplication::applicationDirPath();
				const QString Alternate = Root + "/Effects/Second.gee.json";
				QTimer::singleShot(0, &Window, [Alternate]()
				{
					QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
					if (Dialog)
					{
						Dialog->selectFile(Alternate);
						static_cast<QDialog*>(Dialog)->accept();
					}
				});
				for (QAction* Action : Window.findChildren<QAction*>())
				{
					if (Action->shortcut() == QKeySequence(QKeySequence::SaveAs))
					{
						Action->trigger();
						break;
					}
				}
				if (!QFileInfo::exists(Alternate) || !Redo->isEnabled())
				{
					return 122;
				}
				Redo->trigger();
				const QImage Restored = Read();
				Check("ImageAssignment", Image->currentIndex() == 1);
				Check("PixelsAfterRedo", Restored == Textured);
				Save->trigger();
				Check("PixelsAfterSave", Read() == Textured);
				QFile Report(Root + "/M4.txt");
				Log.flush();
				if (!Report.open(QIODevice::WriteOnly) || Report.write(Results.toUtf8()) != Results.size() ||
				    !Textured.save(Root + "/Before.png") || !Restored.save(Root + "/After.png"))
				{
					return 123;
				}
				return Textured.save(Reference) && Window.close() ? 0 : 95;
			}
			if (Rows->rowCount() != 1 || Count->value() != 64 || Scale->value() != 0.125 || Red->value() != 0.25)
			{
				return 69;
			}
			const QImage Expected(Reference);
			const QImage Actual = Read();
			if (Expected.isNull() || Actual.isNull() || Expected.size() != Actual.size())
			{
				return 76;
			}
			if (Actual != Expected.convertToFormat(QImage::Format_RGBA8888))
			{
				return 77;
			}
			// プリセットで確定した項目も再起動後に手動で変更し、元の値と描画に戻せる。
			QDoubleSpinBox* Acceleration = Window.findChild<QDoubleSpinBox*>("motion.acceleration.y");
			if (!Acceleration || !Acceleration->isEnabled() || Acceleration->value() != 3.)
			{
				return 227;
			}
			Acceleration->setValue(0.);
			const QImage Changed = Read();
			if (Changed.isNull() || Changed == Actual || Acceleration->value() != 0. || !Undo->isEnabled())
			{
				return 228;
			}
			Undo->trigger();
			return Acceleration->value() == 3. && Read() == Actual ? 0 : 229;
		}
		const QFontMetrics Font = Halve->fontMetrics();
		if (!Font.inFont(QChar(u'火')) || !Font.inFont(QChar(u'レ')) || !Font.inFont(QChar(u'A')))
		{
			return 10;
		}
		QAction* English = Window.findChild<QAction*>("en-US");
		QAction* Japanese = Window.findChild<QAction*>("ja-JP");
		if (!English || !Japanese || !Japanese->isChecked() || Lock->text() != "ロック")
		{
			return 11;
		}
		const QString Directory = QApplication::applicationDirPath();
		if (!Window.grab().save(Directory + "/Start.png"))
		{
			return 17;
		}
		English->trigger();
		if (New->text() != "New Project" || !Home->isVisible())
		{
			return 18;
		}
		Japanese->trigger();
		QTimer::singleShot(0, &Window, []()
		{
			QDialog* Dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
			if (Dialog)
			{
				Dialog->grab().save(QApplication::applicationDirPath() + "/NewProject.png");
				Dialog->reject();
			}
		});
		New->trigger();
		if (!Home->isVisible() || Save->isEnabled())
		{
			return 19;
		}
		// 1コマが目盛の最小刻みより短い場合も、往復で正確な時刻に戻る。
		// --work-save では 60 倍すると整数をわずかに超える長さも検査する。
		QTimer::singleShot(0, &Window, [bSaveWork]()
		{
			QWidget* Dialog = QApplication::activeModalWidget();
			Dialog->findChild<QLineEdit*>("duration")->setText(bSaveWork ? "512.2" : "600");
			Dialog->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
		});
		New->trigger();
		QLabel* Stamp = Window.findChild<QLabel*>("Time");
		QAction* Loop = Window.findChild<QAction*>("LoopPlayback");
		QAction* Playback = Window.findChild<QAction*>("Play");
		QKeyEvent Right(QEvent::KeyPress, Qt::Key_Right, Qt::NoModifier);
		QKeyEvent Left(QEvent::KeyPress, Qt::Key_Left, Qt::NoModifier);
		QApplication::sendEvent(Seek, &Right);
		if (!Stamp || !Stamp->text().contains("0.017 s") || !Loop || !Loop->isChecked() || !Playback)
		{
			return 201;
		}
		QApplication::sendEvent(Seek, &Left);
		if (!Stamp->text().contains("0.000 s"))
		{
			return 202;
		}
		Loop->setChecked(false);
		Seek->setValue(Seek->maximum());
		Playback->trigger();
		QEventLoop Wait;
		QTimer::singleShot(150, &Wait, &QEventLoop::quit);
		Wait.exec();
		const QString LastFrame = bSaveWork ? "512.183 s" : "599.983 s";
		if (!Stamp->text().contains(LastFrame) || Playback->text() != "再生")
		{
			return 203;
		}
		QApplication::sendEvent(Seek, &Left);
		if (!Stamp->text().contains(bSaveWork ? "512.167 s" : "599.967 s"))
		{
			return 204;
		}
		QApplication::sendEvent(Seek, &Right);
		if (!Stamp->text().contains(LastFrame))
		{
			return 205;
		}
		Loop->setChecked(true);
		bool bDiscarded = false;
		bool bRejectedZero = false;
		QTimer::singleShot(0, &Window, [&Window, &bRejectedZero, &bDiscarded]()
		{
			QDialog* Dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget());
			if (!Dialog)
			{
				return;
			}
			QLineEdit* Width = Dialog->findChild<QLineEdit*>("width");
			QLineEdit* Height = Dialog->findChild<QLineEdit*>("height");
			QLineEdit* Title = Dialog->findChild<QLineEdit*>("name");
			QDialogButtonBox* Buttons = Dialog->findChild<QDialogButtonBox*>();
			if (!Width || !Height || !Title || !Buttons)
			{
				Dialog->reject();
				return;
			}
			Width->setText("0");
			Buttons->button(QDialogButtonBox::Ok)->click();
			bRejectedZero = Dialog->isVisible();
			Width->setText("1280");
			Height->setText("720");
			Title->setText("First Effect");
			// 長尺試験の空作品も未保存なので、次の作成時には破棄を確認する。
			QTimer::singleShot(0, &Window, [&bDiscarded]()
			{
				QMessageBox* Confirm = qobject_cast<QMessageBox*>(QApplication::activeModalWidget());
				if (Confirm && Confirm->button(QMessageBox::Discard))
				{
					bDiscarded = true;
					Confirm->button(QMessageBox::Discard)->click();
				}
			});
			Buttons->button(QDialogButtonBox::Ok)->click();
		});
		New->trigger();
		QApplication::processEvents();
		QRadioButton* Perspective = Window.findChild<QRadioButton*>("Perspective");
		QRadioButton* Front = Window.findChild<QRadioButton*>("Front");
		QCheckBox* Grid = Window.findChild<QCheckBox*>("Grid");
		if (!Perspective || !Perspective->isChecked() || !Front || !Canvas || !Grid)
		{
			return 31;
		}
		if (!bDiscarded || !bRejectedZero || Home->isVisible() || Rows->rowCount() || Seek->value() ||
		    Count->isEnabled() || Halve->isEnabled() || !Save->isEnabled() ||
		    !Capture(Directory + "/Empty.png"))
		{
			return 20;
		}
		QTemporaryDir Temp;
		if (!Temp.isValid())
		{
			return 21;
		}
		const QSize BeforeSave = Canvas->size();
		if (bSaveEffects && !QDir(Directory).mkpath("Effects"))
		{
			return 104;
		}
		if (bSpatial && !QDir().mkpath(SpatialRoot))
		{
			return 176;
		}
		const QString Path = bSpatial ? SpatialRoot + "/Combined.gee.json" :
		    bSaveEffects ? Directory + "/Effects/Effects.gee.json" :
		    bSaveWork ? Directory + "/OneLayer.gee.json" : Temp.filePath("Empty.gee.json");
		QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
		QTimer::singleShot(0, &Window, [Path]()
		{
			QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget());
			if (Dialog)
			{
				Dialog->selectFile(Path);
				static_cast<QDialog*>(Dialog)->accept();
			}
		});
		Save->trigger();
		QApplication::processEvents();
		if (BeforeSave != Canvas->size())
		{
			return 78;
		}
		QFile Saved(Path);
		if (!Saved.open(QIODevice::ReadOnly))
		{
			return 22;
		}
		const QJsonObject Document = QJsonDocument::fromJson(Saved.readAll()).object();
		Saved.close();
		if (Document.value("name").toString() != "First Effect" || !Document.value("layers").isArray() ||
		    !Document.value("layers").toArray().isEmpty() || Document.value("resolution").toArray().at(0).toInt() != 1280 ||
		    QSettings().value("RecentProjects").toStringList().size() != 1)
		{
			return 23;
		}
		const QList<QPushButton*> Presets = Window.findChildren<QPushButton*>("Preset");
		if (Presets.size() != 11)
		{
			return 24;
		}
		if (bSpatial)
		{
			const QList<QPushButton*> Spatial = Window.findChildren<QPushButton*>("SpatialPreset");
			QMenu* Menu = Window.findChild<QMenu*>("RecentMenu");
			if (Spatial.size() != 4 || !Menu || Menu->actions().size() != 1)
			{
				return 152;
			}
			const QImage Empty = Read();
			for (int I = 0; I < 4; ++I)
			{
				Spatial[I]->click();
				Seek->setValue(I == 1 ? 3000 : 600);
				const QImage Before = Read();
				const QString Id = I == 0 ? "shape.width" : I == 1 ? "shape.source.amount" :
				    I == 2 ? "shape.source.jitter" : "emit.rate";
				QDoubleSpinBox* Field = Window.findChild<QDoubleSpinBox*>(Id);
				if (!Field || !Field->isEnabled() || Rows->rowCount() != (I == 1 || I == 2 ? 3 : 1) ||
				    Before.isNull() || Before == Empty || !Before.save(Directory + "/Spatial" + QString::number(I + 3) + ".png"))
				{
					return 153 + I;
				}
				Seek->setValue(4000);
				Seek->setValue(I == 1 ? 3000 : 600);
				if (Read() != Before)
				{
					return 157 + I;
				}
				if (I == 0)
				{
					// 同じ時刻、同じ形状のまま非一様な画像のU移動だけを比較する。
					QPushButton* Import = Window.findChild<QPushButton*>("Import");
					QDoubleSpinBox* Speed = Window.findChild<QDoubleSpinBox*>("surface.uvSpeed.x");
					const QString File = Temp.filePath("Stripe.png");
					QImage Stripe(2, 2, QImage::Format_RGBA8888);
					Stripe.fill(Qt::white);
					Stripe.setPixelColor(0, 0, Qt::transparent);
					Stripe.setPixelColor(0, 1, Qt::transparent);
					if (!Import || !Speed || !Stripe.save(File))
					{
						return 177;
					}
					QTimer::singleShot(0, &Window, [File]()
					{
						if (QFileDialog* Dialog = qobject_cast<QFileDialog*>(QApplication::activeModalWidget()))
						{
							Dialog->selectFile(File);
							static_cast<QDialog*>(Dialog)->accept();
						}
					});
					Import->click();
					const QImage Scrolled = Read();
					Speed->setValue(0);
					if (Scrolled.isNull() || Scrolled == Before || Read() == Scrolled)
					{
						return 178;
					}
					Undo->trigger();
					Undo->trigger();
					if (Read() != Before)
					{
						return 179;
					}
				}
				Field->setValue(I == 3 ? 0 : .25);
				const QImage After = Read();
				if (After.isNull() || After == Before)
				{
					return 161 + I;
				}
				Undo->trigger();
				if (Read() != Before)
				{
					return 165 + I;
				}
				if (I == 2)
				{
					// 始点だけを消す場合は参照元の帯を示し、追加の履歴と選択を維持する。
					Rows->setCurrentCell(0, 0, QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows);
					QAction* Remove = Window.findChild<QAction*>("Remove");
					if (!Remove || !Remove->isEnabled())
					{
						return 196;
					}
					const QImage SelectedBeamSource = Read();
					bool bNamedBeam = false;
					QTimer::singleShot(0, &Window, [&bNamedBeam]()
					{
						if (QMessageBox* Box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget()))
						{
							bNamedBeam = Box->text().contains("レーザー");
							Box->accept();
						}
					});
					Remove->trigger();
					QApplication::processEvents();
					if (!bNamedBeam || Rows->rowCount() != 3 || Rows->currentRow() != 0 ||
					    SelectedBeamSource.isNull() || Read() != SelectedBeamSource)
					{
						return 197;
					}
				}
				Undo->trigger();
				if (Rows->rowCount() || Read() != Empty)
				{
					return 169 + I;
				}
			}
			for (QPushButton* Example : Spatial)
			{
				Example->click();
			}
			Seek->setValue(600);
			const QImage Combined = Read();
			Save->trigger();
			if (Rows->rowCount() != 8 || Combined.isNull() || Window.windowTitle().contains('*'))
			{
				return 173;
			}
			return Combined.save(CombinedPath) && Window.close() ? 0 : 174;
		}
		if (QApplication::arguments().contains("--ai-test"))
		{
			Canvas->setFixedSize(480, 270);
			return RunProposalTest(Window, Temp.path(), Read);
		}
		if (bSaveEffects)
		{
			Presets[2]->click();
			Presets[1]->click();
			Presets[0]->click();
			Count->setValue(24);
			Seek->setValue(500);
			const QImage Hit = Read();
			if (Rows->rowCount() != 3 || Hit.isNull() || !Hit.save(Reference) || !Capture(Directory + "/Hit.png"))
			{
				return 80;
			}
			Save->trigger();
			return Window.close() ? 0 : 81;
		}
		if (bSaveWork)
		{
			Presets.first()->click();
			QPushButton* Rise = Window.findChild<QPushButton*>("RiseMotion");
			if (!Rise || !Rise->isEnabled())
			{
				return 232;
			}
			QTimer::singleShot(0, &Window, []()
			{
				if (QDialog* Dialog = qobject_cast<QDialog*>(QApplication::activeModalWidget()))
				{
					Dialog->accept();
				}
			});
			Rise->click();
			Seek->setValue(500);
			Count->setValue(64);
			const QImage Initial = Read();
			Scale->setValue(0.125);
			const QImage Scaled = Read();
			Red->setValue(0.25);
			const QImage Edited = Read();
			Save->trigger();
			QApplication::processEvents();
			return Initial.isNull() || Scaled.isNull() || Initial == Scaled || Scaled == Edited ||
			    Read() != Edited || !Edited.save(Reference) || !Window.close() ? 70 : 0;
		}
		for (QPushButton* Preset : Presets)
		{
			Preset->click();
			if (Rows->rowCount() != 1)
			{
				return 25;
			}
			if (Preset == Presets.front() && !CheckEditPresets(Window, Seek, Undo, Lock, Rows, Presets[1]))
			{
				return 235;
			}
			if (Preset == Presets.front() && !CheckTimeline(Window, Rows, Seek, Undo, Lock, Capture))
			{
				return 226;
			}
			Undo->trigger();
			if (Rows->rowCount() != 0)
			{
				return 26;
			}
		}
		QApplication::processEvents();
		QMenu* Recent = Window.findChild<QMenu*>("RecentMenu");
		if (!Recent || Recent->actions().size() != 1)
		{
			return 27;
		}
		Front->click();
		Recent->actions().first()->trigger();
		if (!Perspective->isChecked() || Rows->rowCount() || !Window.windowTitle().contains("First Effect"))
		{
			return 28;
		}
		if (QApplication::arguments().contains("--no-sample"))
		{
			return QFileInfo::exists(Directory + "/SolarBurst.gee.json") ? 29 : 0;
		}
		Front->click();
		Sample->trigger();
		if (!Perspective->isChecked() || Rows->rowCount() != 3 || !Count->isEnabled() || QSettings().value("RecentProjects").toStringList().size() != 1)
		{
			return 30;
		}
		Seek->setValue(4700);
		QApplication::processEvents();
		const double Before = Count->value();
		if (Before <= 0 || !Capture(Directory + "/Preview.png"))
		{
			return 4;
		}
		// 発生数だけを保護し、別項目の編集、選択の往復、解除を確認する。
		QMenu* PropertiesMenu = Window.findChild<QMenu*>("PropertyLocks");
		QDoubleSpinBox* Strength = Window.findChild<QDoubleSpinBox*>("surface.opacity");
		if (!PropertiesMenu || !Strength || !PropertiesMenu->isEnabled())
		{
			return 211;
		}
		PropertiesMenu->aboutToShow();
		QAction* ProtectCount = PropertiesMenu->findChild<QAction*>("emit.count");
		if (!ProtectCount)
		{
			return 212;
		}
		ProtectCount->trigger();
		const double OpacityBefore = Strength->value();
		Strength->setValue(OpacityBefore == .3 ? .6 : .3);
		if (Count->isEnabled() || Halve->isEnabled() || !Strength->isEnabled() || Strength->value() == OpacityBefore)
		{
			return 213;
		}
		Undo->trigger();
		Rows->setCurrentCell(1, 0);
		Rows->setCurrentCell(0, 0);
		PropertiesMenu->aboutToShow();
		ProtectCount = PropertiesMenu->findChild<QAction*>("emit.count");
		if (!ProtectCount || !ProtectCount->isChecked() || Count->isEnabled() || Strength->value() != OpacityBefore)
		{
			return 214;
		}
		ProtectCount->trigger();
		if (!Count->isEnabled() || !Halve->isEnabled() || Count->value() != Before)
		{
			return 215;
		}
		// グリッドを消して、視点操作で作品自体の投影が変わることを確認する。
		Grid->click();
		const QImage DefaultView = Read();
		const auto Mouse = [Canvas](QEvent::Type Type, QPointF Point, Qt::MouseButton Button, Qt::MouseButtons Buttons)
		{
			QMouseEvent Event(Type, Point, Canvas->mapToGlobal(Point), Button, Buttons, Qt::NoModifier);
			QApplication::sendEvent(Canvas, &Event);
		};
		Mouse(QEvent::MouseButtonPress, {80, 90}, Qt::LeftButton, Qt::LeftButton);
		Mouse(QEvent::MouseMove, {170, 125}, Qt::NoButton, Qt::LeftButton);
		Mouse(QEvent::MouseButtonRelease, {170, 125}, Qt::LeftButton, Qt::NoButton);
		const QImage Rotated = Read();
		const QString Unchanged = Window.windowTitle();
		if (DefaultView.isNull() || Rotated.isNull() || Rotated == DefaultView)
		{
			return 32;
		}
		Front->click();
		if (!Front->isChecked() || Read() == Rotated)
		{
			return 33;
		}
		Perspective->click();
		if (Read() != Rotated)
		{
			return 34;
		}
		Mouse(QEvent::MouseButtonDblClick, {80, 90}, Qt::LeftButton, Qt::LeftButton);
		if (Read() != DefaultView || Seek->value() != 4700 || Window.windowTitle() != Unchanged)
		{
			return 35;
		}
		Grid->click();
		QLineEdit* Name = Window.findChild<QLineEdit*>("LayerName");
		QLineEdit* Search = Window.findChild<QLineEdit*>("PresetSearch");
		QPushButton* Compare = Window.findChild<QPushButton*>("Compare");
		if (!Name || !Search || !Compare)
		{
			return 14;
		}
		const QString LayerName = Name->text();
		Name->setCursorPosition(int(LayerName.size()));
		QInputMethodEvent ComposeName("ひばな", {});
		QApplication::sendEvent(Name, &ComposeName);
		QKeyEvent Enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
		QApplication::sendEvent(Name, &Enter);
		if (Name->text() != LayerName || Window.windowTitle() != Unchanged)
		{
			return 73;
		}
		QInputMethodEvent CommitName;
		CommitName.setCommitString("・試験");
		QApplication::sendEvent(Name, &CommitName);
		QKeyEvent Confirm(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
		QApplication::sendEvent(Name, &Confirm);
		if (Name->text() != LayerName + "・試験" || Window.windowTitle() == Unchanged)
		{
			return 74;
		}
		Undo->trigger();
		if (Name->text() != LayerName || Window.windowTitle() != Unchanged)
		{
			return 75;
		}
		Lock->click();
		QInputMethodEvent Preedit("ひ", {});
		QApplication::sendEvent(Search, &Preedit);
		QAction* Play = Window.findChild<QAction*>("Play");
		QObject Listener;
		int Triggered = 0;
		if (!Play)
		{
			return 71;
		}
		QObject::connect(Play, &QAction::triggered, &Listener, [&Triggered]() { ++Triggered; });
		for (const Qt::Key Key : {Qt::Key_Space, Qt::Key_Return, Qt::Key_Enter, Qt::Key_Escape})
		{
			QKeyEvent Override(QEvent::ShortcutOverride, Key, Qt::NoModifier);
			QApplication::sendEvent(Search, &Override);
			QKeyEvent Press(QEvent::KeyPress, Key, Qt::NoModifier);
			QApplication::sendEvent(Search, &Press);
			if (!Override.isAccepted() || !Press.isAccepted() || Triggered || Seek->value() != 4700)
			{
				return 72;
			}
		}
		English->trigger();
		if (Lock->text() != "ロック")
		{
			return 15;
		}
		QInputMethodEvent Done;
		Done.setCommitString("火花");
		QApplication::sendEvent(Search, &Done);
		QApplication::processEvents();
		if (Search->text() != "火花" || !Lock->isChecked() || Lock->text() != "Lock" || QSettings().value("DisplayLanguage").toString() != "en-US")
		{
			return 12;
		}
		Japanese->trigger();
		if (Count->isEnabled() || Halve->isEnabled())
		{
			return 5;
		}
		Lock->click();
		Count->setValue(24);
		Seek->setValue(5000);
		Halve->click();
		if (!Accept->isEnabled() || Count->value() != 24)
		{
			return 6;
		}
		const QString Title = Window.windowTitle();
		English->trigger();
		QApplication::processEvents();
		if (!Perspective->isChecked() || !Accept->isEnabled() || Accept->text() != "Apply" || Seek->value() != 5000 ||
		    Count->value() != 24 || Name->text() != LayerName || Window.windowTitle() != Title ||
		    !Capture(Directory + "/English.png"))
		{
			return 13;
		}
		QComboBox* AssetKind = Window.findChild<QComboBox*>("AssetKind");
		if (!AssetKind || AssetKind->currentText() != "All assets")
		{
			return 230;
		}
		QStyleOptionComboBox Options;
		Options.initFrom(AssetKind);
		Options.frame = AssetKind->hasFrame();
		const QRect Field = AssetKind->style()->subControlRect(
		    QStyle::CC_ComboBox, &Options, QStyle::SC_ComboBoxEditField, AssetKind);
		if (Field.width() < AssetKind->fontMetrics().horizontalAdvance(AssetKind->currentText()))
		{
			return 231;
		}
		Compare->click();
		if (Compare->text() != "Show proposal" || !Accept->isEnabled())
		{
			return 16;
		}
		Compare->click();
		Accept->click();
		Japanese->trigger();
		if (Count->value() != 12)
		{
			return 7;
		}
		Undo->trigger();
		if (Count->value() != 24)
		{
			return 8;
		}
		Redo->trigger();
		return Count->value() == 12 ? 0 : 9;
	}
}
