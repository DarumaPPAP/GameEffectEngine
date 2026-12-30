#include "ProjectSetup.h"
#include "DocumentValidation.h"
#include "Localization.h"
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUuid>
#include <cstdint>

namespace GEE::Editor
{
	using namespace Core;

	std::optional<FEffectDocument> CreateProject(QWidget* Parent, const FLocalization& Strings)
	{
		QDialog Dialog(Parent);
		Dialog.setWindowTitle(Strings.Text("New"));
		Dialog.setMinimumWidth(370);
		QFormLayout Form(&Dialog);
		Form.setContentsMargins(18, 18, 18, 18);
		Form.setVerticalSpacing(10);
		const auto Field = [&](const QString& Caption, const QString& Value, const char* Id)
		{
			QLineEdit* Input = new QLineEdit(Value);
			Input->setObjectName(Id);
			Form.addRow(Caption, Input);
			return Input;
		};
		QLineEdit* Name = Field(Strings.Text("ProjectName"), Strings.Text("Untitled"), "name");
		QLineEdit* Width = Field(Strings.Text("Width"), "1920", "width");
		QLineEdit* Height = Field(Strings.Text("Height"), "1080", "height");
		QLineEdit* Fps = Field(Strings.Text("FrameRate"), "60", "fps");
		QLineEdit* Duration = Field(Strings.Text("Duration"), "5", "duration");
		QLineEdit* Seed = Field(Strings.Text("Seed"), "0", "seed");
		QLabel Error;
		Error.setStyleSheet("color: #ffb784");
		Error.setWordWrap(true);
		Form.addRow(&Error);
		Error.hide();
		QDialogButtonBox Buttons(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
		Buttons.button(QDialogButtonBox::Ok)->setText(Strings.Text("Create"));
		Buttons.button(QDialogButtonBox::Cancel)->setText(Strings.Text("Cancel"));
		Form.addRow(&Buttons);
		FEffectDocument Document;
		Document.DocumentId.Value = "project-" + QUuid::createUuid().toString(QUuid::WithoutBraces).toStdString();
		QObject::connect(&Buttons, &QDialogButtonBox::rejected, &Dialog, &QDialog::reject);
		QObject::connect(&Buttons, &QDialogButtonBox::accepted, &Dialog, [&]()
		{
			const auto Invalid = [&](QLineEdit* Input, const QString& Message)
			{
				Error.setText(Message);
				Error.show();
				Input->setFocus();
				Input->selectAll();
			};
			Document.Name = Name->text().trimmed().toStdString();
			if (Document.Name.empty())
			{
				Invalid(Name, Strings.Text("RequiredName"));
				return;
			}
			const auto ReadInteger = [&](QLineEdit* Input, std::uint32_t& OutValue)
			{
				bool bValid = false;
				OutValue = Input->text().toUInt(&bValid);
				if (!bValid || (OutValue == 0 && Input != Seed))
				{
					Invalid(Input, Input == Seed ? Strings.Text("InvalidSeed") : Strings.Text("PositiveInteger"));
					return false;
				}
				return true;
			};
			if (!ReadInteger(Width, Document.Resolution[0]) || !ReadInteger(Height, Document.Resolution[1]) ||
			    !ReadInteger(Fps, Document.FramesPerSecond) || !ReadInteger(Seed, Document.Seed))
			{
				return;
			}
			Document.DurationSeconds = Duration->text().toDouble();
			if (!ValidateDocument(Document, ETimePrecision::Evaluation))
			{
				Invalid(Duration, Strings.Text("InvalidDuration"));
				return;
			}
			Dialog.accept();
		});
		Name->selectAll();
		if (Dialog.exec() != QDialog::Accepted)
		{
			return std::nullopt;
		}
		return Document;
	}

	std::array<FEffectLayer, 8> BuiltInPresets()
	{
		std::array<FEffectLayer, 8> Layers{};
		for (FEffectLayer& Layer : Layers)
		{
			Layer.bIsVisible = true;
			Layer.EndTimeSeconds = 1;
			Layer.Transform.Scale = {1, 1, 1};
			Layer.Surface.Opacity = 1;
			Layer.Surface.Emission = 1;
			Layer.Surface.Blend = EBlendMode::Additive;
		}
		// 層名は保存データ。表示言語で生成結果が変わらないよう原型に保持する。
		FEffectLayer& Sparks = Layers[0];
		Sparks.LayerId.Value = "sparks";
		Sparks.Name = "火花";
		Sparks.Transform.Scale = {0.032, 0.032, 0.032};
		Sparks.Shape = FPlaneShape{EFacing::Velocity, 5};
		Sparks.Emission = FBurstEmission{96, FPointRegion{}, {0.32, 0.67}, {32, 135}, EDirection::Radial, EEmissionSpace::World};
		Sparks.Surface.Color = {1, 0.48, 0.15};

		FEffectLayer& Ring = Layers[1];
		Ring.LayerId.Value = "ring";
		Ring.Name = "リング";
		Ring.Shape = FArcShape{EArcKind::Ring, 0.1, 0.012, 360, {0, 1}, 1};
		Ring.Surface.Color = {1, 0.55, 0.24};

		FEffectLayer& Flash = Layers[2];
		Flash.LayerId.Value = "flash";
		Flash.Name = "閃光";
		Flash.EndTimeSeconds = 0.35;
		Flash.Shape = FArcShape{EArcKind::Circle, 0.28, 0.01, 360, {0, 1}, 1};
		Flash.Surface.Color = {1, 0.78, 0.42};
		// 短い作品でも終了時刻を越えないよう、追加する曲線は寿命比で保持する。
		const auto Curve = [](const char* Property, double From, double Begin, double To, double End)
		{
			FEffectTrack Track;
			Track.PropertyId = Property;
			Track.TimeAxis = ETimeAxis::LifeRatio;
			Track.Keys = {{{"a"}, Begin, From, EInterpolationMode::Linear, {}},
			              {{"b"}, End, To, EInterpolationMode::Linear, {}}};
			return Track;
		};
		Sparks.Tracks.push_back(Curve("surface.opacity", 1, 0.45, 0, 1));
		Ring.Tracks.push_back(Curve("shape.radius", 0.1, 0, 2.3, 1));
		Ring.Tracks.push_back(Curve("surface.opacity", 0.95, 0.38, 0, 0.86));
		Flash.Tracks.push_back(Curve("surface.opacity", 1, 0, 0, 1));
		FEffectLayer& Sector = Layers[3];
		Sector.LayerId.Value = "sector";
		Sector.Name = "扇形";
		Sector.Transform.RotationDegrees = {-90, 0, 0};
		Sector.Shape = FArcShape{EArcKind::Sector, 1.2, 0.02, 90, {0, 1}, 1};
		Sector.Surface.Color = {1, 0.22, 0.05};
		Sector.Surface.Opacity = 0.55;
		Sector.Surface.Blend = EBlendMode::Alpha;

		FEffectLayer& Arcs = Layers[4];
		Arcs.LayerId.Value = "arcs";
		Arcs.Name = "反復円弧";
		Arcs.Transform.RotationDegrees = {-90, 0, 0};
		Arcs.Shape = FArcShape{EArcKind::Ring, 1.2, 0.055, 48, {0, 1}, 6};
		Arcs.Motion.SpinDegreesPerSecond[2] = 60;
		Arcs.Surface.Color = {1, 0.68, 0.18};

		FEffectLayer& Plane = Layers[5];
		Plane.LayerId.Value = "plane";
		Plane.Name = "平面";
		Plane.Shape = FPlaneShape{EFacing::Fixed, 1};
		Plane.Surface.Blend = EBlendMode::Alpha;
		Plane.Surface.Color = {1, 1, 1};

		FEffectLayer& Line = Layers[6];
		Line.LayerId.Value = "line";
		Line.Name = "直線";
		Line.Shape = FLineShape{ELineKind::Line, {{0, 0, 0}, {1, 0, 0}}, 0.04, {0, 1}, 1};
		Line.Surface.Color = {0.25, 0.8, 1};

		FEffectLayer& Polyline = Layers[7];
		Polyline.LayerId.Value = "polyline";
		Polyline.Name = "折れ線";
		Polyline.Shape = FLineShape{ELineKind::Polyline, {{-0.5, 0, 0}, {0, 0.5, 0}, {0.5, 0, 0}}, 0.04, {0, 1}, 1};
		Polyline.Surface.Color = Line.Surface.Color;
		return Layers;
	}
}
