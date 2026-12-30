#include "DocumentJson.h"
#include "EffectDocument.h"
#include <yyjson.h>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <variant>
#include <vector>

namespace GEE::Persistence::Private
{
	using namespace GEE::Core;

	namespace
	{
		// 文字列は書き出し完了まで生存する作品本体から借りる。
		class FDocumentJsonWriter
		{
		public:
			explicit FDocumentJsonWriter(yyjson_mut_doc* InDoc) : Doc(InDoc)
			{
			}

			template<typename T>
			yyjson_mut_val* WriteRoot(const T& Document)
			{
				return Write(Document);
			}

		private:
			yyjson_mut_doc* Doc;

			template <typename T> bool Add(yyjson_mut_val* Object, const char* Name, const T& Value)
			{
				yyjson_mut_val* Item = Write(Value);
				return Item && yyjson_mut_obj_add_val(Doc, Object, Name, Item);
			}

			yyjson_mut_val* Write(const std::string& Value)
			{
				return yyjson_mut_strn(Doc, Value.data(), Value.size());
			}

			yyjson_mut_val* Write(double Value)
			{
				return yyjson_mut_real(Doc, Value);
			}

			yyjson_mut_val* Write(bool bValue)
			{
				return yyjson_mut_bool(Doc, bValue);
			}

			yyjson_mut_val* Write(std::uint32_t Value)
			{
				return yyjson_mut_uint(Doc, Value);
			}

			template <typename T> yyjson_mut_val* WriteArray(const T& Values)
			{
				yyjson_mut_val* Array = yyjson_mut_arr(Doc);
				for (const typename T::value_type& Value : Values)
				{
					if (!yyjson_mut_arr_add_val(Array, Write(Value)))
					{
						return nullptr;
					}
				}
				return Array;
			}

			template <typename T, std::size_t Size> yyjson_mut_val* Write(const std::array<T, Size>& Values)
			{
				return WriteArray(Values);
			}

			template <typename T> yyjson_mut_val* Write(const std::vector<T>& Values)
			{
				return WriteArray(Values);
			}

			yyjson_mut_val* Write(const FDocumentId& Value)
			{
				return Write(Value.Value);
			}

			yyjson_mut_val* Write(const FLayerId& Value)
			{
				return Write(Value.Value);
			}

			yyjson_mut_val* Write(const FAssetId& Value)
			{
				return Write(Value.Value);
			}

			yyjson_mut_val* Write(const FKeyId& Value)
			{
				return Write(Value.Value);
			}

			yyjson_mut_val* Write(const EAssetKind& Value)
			{
				switch (Value)
				{
					case EAssetKind::Image:
						return yyjson_mut_str(Doc, "image");
					case EAssetKind::Mesh:
						return yyjson_mut_str(Doc, "mesh");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FEffectAsset& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "id", Value.AssetId) || !Add(Object, "name", Value.Name) ||
				    !Add(Object, "kind", Value.Kind) || !Add(Object, "path", Value.RelativePath))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const ETimeAxis& Value)
			{
				switch (Value)
				{
					case ETimeAxis::Seconds:
						return yyjson_mut_str(Doc, "seconds");
					case ETimeAxis::LifeRatio:
						return yyjson_mut_str(Doc, "life");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const EInterpolationMode& Value)
			{
				switch (Value)
				{
					case EInterpolationMode::Hold:
						return yyjson_mut_str(Doc, "hold");
					case EInterpolationMode::Linear:
						return yyjson_mut_str(Doc, "linear");
					case EInterpolationMode::Bezier:
						return yyjson_mut_str(Doc, "bezier");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FEffectKey& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "id", Value.KeyId) || !Add(Object, "time", Value.Time) ||
				    !Add(Object, "value", Value.Value) || !Add(Object, "interpolation", Value.Interpolation) ||
				    (Value.Handles && !Add(Object, "handles", *Value.Handles)))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEffectTrack& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "property", Value.PropertyId) || !Add(Object, "axis", Value.TimeAxis) ||
				    !Add(Object, "keys", Value.Keys))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEffectTransform& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "position", Value.PositionMeters) ||
				    !Add(Object, "rotation", Value.RotationDegrees) || !Add(Object, "scale", Value.Scale))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FPointRegion&)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "point"))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FCircleRegion& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "circle"))
				{
					return nullptr;
				}
				if (!Add(Object, "radius", Value.RadiusMeters))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FSphereRegion& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "sphere"))
				{
					return nullptr;
				}
				if (!Add(Object, "radius", Value.RadiusMeters))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FPlaneRegion& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "plane"))
				{
					return nullptr;
				}
				if (!Add(Object, "extent", Value.ExtentMeters))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FConeRegion& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "cone"))
				{
					return nullptr;
				}
				if (!Add(Object, "radius", Value.RadiusMeters) || !Add(Object, "height", Value.HeightMeters))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEmissionRegion& Value)
			{
				return std::visit(
				    [this](const auto& Item)
				    {
					    return Write(Item);
				    },
				    Value);
			}

			yyjson_mut_val* Write(const EDirection& Value)
			{
				switch (Value)
				{
					case EDirection::Radial:
						return yyjson_mut_str(Doc, "radial");
					case EDirection::Up:
						return yyjson_mut_str(Doc, "up");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const EEmissionSpace& Value)
			{
				switch (Value)
				{
					case EEmissionSpace::Follow:
						return yyjson_mut_str(Doc, "follow");
					case EEmissionSpace::World:
						return yyjson_mut_str(Doc, "world");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FSingleEmission&)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "single"))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FBurstEmission& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "burst"))
				{
					return nullptr;
				}
				if (!Add(Object, "count", Value.BurstCount) || !Add(Object, "region", Value.Region) ||
				    !Add(Object, "life", Value.LifeSeconds) || !Add(Object, "speed", Value.SpeedMetersPerSecond) ||
				    !Add(Object, "direction", Value.Direction) || !Add(Object, "space", Value.Space))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FRateEmission& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "rate"))
				{
					return nullptr;
				}
				if (!Add(Object, "rate", Value.ParticlesPerSecond) || !Add(Object, "region", Value.Region) ||
				    !Add(Object, "life", Value.LifeSeconds) || !Add(Object, "speed", Value.SpeedMetersPerSecond) ||
				    !Add(Object, "direction", Value.Direction) || !Add(Object, "space", Value.Space))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEmission& Value)
			{
				return std::visit(
				    [this](const auto& Item)
				    {
					    return Write(Item);
				    },
				    Value);
			}

			yyjson_mut_val* Write(const FEffectMotion& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "acceleration", Value.Acceleration) || !Add(Object, "drag", Value.Drag) ||
				    !Add(Object, "spin", Value.SpinDegreesPerSecond) ||
				    !Add(Object, "amplitude", Value.AmplitudeMeters) ||
				    !Add(Object, "frequency", Value.FrequencyHz) ||
				    (Value.OffsetMeters && !Add(Object, "offset", *Value.OffsetMeters)) ||
				    (Value.RotationDegrees && !Add(Object, "rotation", *Value.RotationDegrees)) ||
				    (Value.Scale && !Add(Object, "scale", *Value.Scale)) ||
				    (Value.Path && !Add(Object, "path", *Value.Path)) ||
				    (Value.Progress && !Add(Object, "progress", *Value.Progress)))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const EArcKind& Value)
			{
				switch (Value)
				{
					case EArcKind::Circle:
						return yyjson_mut_str(Doc, "circle");
					case EArcKind::Ring:
						return yyjson_mut_str(Doc, "ring");
					case EArcKind::Sector:
						return yyjson_mut_str(Doc, "sector");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FArcShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "kind", Value.Kind) || !Add(Object, "radius", Value.RadiusMeters) ||
				    !Add(Object, "width", Value.WidthMeters) || !Add(Object, "angle", Value.AngleDegrees) ||
				    !Add(Object, "trim", Value.Trim) || !Add(Object, "copies", Value.Copies))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const ELineKind& Value)
			{
				switch (Value)
				{
					case ELineKind::Line:
						return yyjson_mut_str(Doc, "line");
					case ELineKind::Polyline:
						return yyjson_mut_str(Doc, "polyline");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FLineShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "kind", Value.Kind) || !Add(Object, "points", Value.Points) ||
				    !Add(Object, "width", Value.WidthMeters) || !Add(Object, "trim", Value.Trim) ||
				    !Add(Object, "copies", Value.Copies))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const EFacing& Value)
			{
				switch (Value)
				{
					case EFacing::Camera:
						return yyjson_mut_str(Doc, "camera");
					case EFacing::Fixed:
						return yyjson_mut_str(Doc, "fixed");
					case EFacing::Velocity:
						return yyjson_mut_str(Doc, "velocity");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FPlaneShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "plane"))
				{
					return nullptr;
				}
				if (!Add(Object, "facing", Value.Facing) || !Add(Object, "stretch", Value.Stretch))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const ESolidKind& Value)
			{
				switch (Value)
				{
					case ESolidKind::Sphere:
						return yyjson_mut_str(Doc, "sphere");
					case ESolidKind::Cylinder:
						return yyjson_mut_str(Doc, "cylinder");
					case ESolidKind::Cone:
						return yyjson_mut_str(Doc, "cone");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FSolidShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "kind", Value.Kind))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FMeshShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "mesh"))
				{
					return nullptr;
				}
				if (!Add(Object, "asset", Value.AssetId))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FRibbonPath& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "path"))
				{
					return nullptr;
				}
				if (!Add(Object, "points", Value.Points) || !Add(Object, "trim", Value.Trim))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FRibbonEnds& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "ends"))
				{
					return nullptr;
				}
				if (!Add(Object, "start", Value.StartLayerId) || !Add(Object, "end", Value.EndLayerId) ||
				    !Add(Object, "jitter", Value.JitterMeters))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const EHistoryLimit& Value)
			{
				switch (Value)
				{
					case EHistoryLimit::Seconds:
						return yyjson_mut_str(Doc, "seconds");
					case EHistoryLimit::Meters:
						return yyjson_mut_str(Doc, "meters");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FRibbonHistory& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "mode", "history"))
				{
					return nullptr;
				}
				if (!Add(Object, "target", Value.TargetLayerId) || !Add(Object, "limit", Value.Limit) ||
				    !Add(Object, "amount", Value.Amount))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FRibbonSource& Value)
			{
				return std::visit(
				    [this](const auto& Item)
				    {
					    return Write(Item);
				    },
				    Value);
			}

			yyjson_mut_val* Write(const ERibbonUV& Value)
			{
				switch (Value)
				{
					case ERibbonUV::Stretch:
						return yyjson_mut_str(Doc, "stretch");
					case ERibbonUV::Repeat:
						return yyjson_mut_str(Doc, "repeat");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FRibbonShape& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!yyjson_mut_obj_add_str(Doc, Object, "kind", "ribbon"))
				{
					return nullptr;
				}
				if (!Add(Object, "width", Value.WidthMeters) || !Add(Object, "uv", Value.UV) ||
				    !Add(Object, "fade", Value.Fade) || !Add(Object, "source", Value.Source))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEffectShape& Value)
			{
				return std::visit(
				    [this](const auto& Item)
				    {
					    return Write(Item);
				    },
				    Value);
			}

			yyjson_mut_val* Write(const FDissolveSettings& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "noise", Value.NoiseId) || !Add(Object, "threshold", Value.Threshold) ||
				    !Add(Object, "edge", Value.Edge) || !Add(Object, "edgeColor", Value.EdgeColor))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FSpriteSheet& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "columns", Value.Columns) || !Add(Object, "rows", Value.Rows) ||
				    !Add(Object, "start", Value.StartFrameIndex) || !Add(Object, "count", Value.FrameCount) ||
				    !Add(Object, "fps", Value.FramesPerSecond) || !Add(Object, "loop", Value.bLoop))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const EBlendMode& Value)
			{
				switch (Value)
				{
					case EBlendMode::Alpha:
						return yyjson_mut_str(Doc, "alpha");
					case EBlendMode::Additive:
						return yyjson_mut_str(Doc, "add");
				}
				return nullptr;
			}

			yyjson_mut_val* Write(const FEffectSurface& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "color", Value.Color) || !Add(Object, "opacity", Value.Opacity) ||
				    !Add(Object, "emission", Value.Emission) || !Add(Object, "blend", Value.Blend) ||
				    !Add(Object, "uvSpeed", Value.UVSpeed) || !Add(Object, "uvSpin", Value.UVSpin) ||
				    (Value.ImageId && !Add(Object, "image", *Value.ImageId)) ||
				    (Value.MaskId && !Add(Object, "mask", *Value.MaskId)) ||
				    (Value.Dissolve && !Add(Object, "dissolve", *Value.Dissolve)) ||
				    (Value.Sheet && !Add(Object, "sheet", *Value.Sheet)))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEffectLayer& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "id", Value.LayerId) || !Add(Object, "name", Value.Name) ||
				    !Add(Object, "visible", Value.bIsVisible) ||
				    (Value.ParentLayerId && !Add(Object, "parent", *Value.ParentLayerId)) ||
				    !Add(Object, "start", Value.StartTimeSeconds) || !Add(Object, "end", Value.EndTimeSeconds) ||
				    (Value.PeriodSeconds && !Add(Object, "period", *Value.PeriodSeconds)) ||
				    !Add(Object, "transform", Value.Transform) || !Add(Object, "emit", Value.Emission) ||
				    !Add(Object, "motion", Value.Motion) || !Add(Object, "shape", Value.Shape) ||
				    !Add(Object, "surface", Value.Surface) || !Add(Object, "tracks", Value.Tracks))
				{
					return nullptr;
				}
				return Object;
			}

			yyjson_mut_val* Write(const FEffectDocument& Value)
			{
				yyjson_mut_val* Object = yyjson_mut_obj(Doc);
				if (!Add(Object, "version", Value.FormatVersion) || !Add(Object, "id", Value.DocumentId) ||
				    !Add(Object, "name", Value.Name) || !Add(Object, "duration", Value.DurationSeconds) ||
				    !Add(Object, "fps", Value.FramesPerSecond) || !Add(Object, "resolution", Value.Resolution) ||
				    !Add(Object, "seed", Value.Seed) || !Add(Object, "assets", Value.Assets) ||
				    !Add(Object, "layers", Value.Layers))
				{
					return nullptr;
				}
				return Object;
			}
		};
	}

	template<typename T>
	static std::expected<std::string, FDocumentError> SerializeJson(const T& Document)
	{
		const FDocumentError Error{EDocumentError::InvalidDocument, "/", "JSONに変換できません"};
		std::unique_ptr<yyjson_mut_doc, decltype(&yyjson_mut_doc_free)> Doc(yyjson_mut_doc_new(nullptr),
		                                                                    yyjson_mut_doc_free);
		if (!Doc)
		{
			return std::unexpected(Error);
		}
		yyjson_mut_val* Root = FDocumentJsonWriter(Doc.get()).WriteRoot(Document);
		if (!Root)
		{
			return std::unexpected(Error);
		}
		yyjson_mut_doc_set_root(Doc.get(), Root);
		std::size_t Length = 0;
		std::unique_ptr<char, decltype(&std::free)> Output(
		    yyjson_mut_write(Doc.get(), YYJSON_WRITE_PRETTY_TWO_SPACES | YYJSON_WRITE_NEWLINE_AT_END, &Length),
		    std::free);
		if (!Output)
		{
			return std::unexpected(Error);
		}
		return std::string(Output.get(), Length);
	}

	std::expected<std::string, FDocumentError> WriteDocumentJson(const FEffectDocument& Document)
	{
		return SerializeJson(Document);
	}
}

namespace GEE::Persistence
{
	std::expected<std::string, FDocumentError> WriteLayerJson(const Core::FEffectLayer& Layer)
	{
		return Private::SerializeJson(Layer);
	}

	std::expected<std::string, FDocumentError> WriteTrackJson(const Core::FEffectTrack& Track)
	{
		return Private::SerializeJson(Track);
	}
}
