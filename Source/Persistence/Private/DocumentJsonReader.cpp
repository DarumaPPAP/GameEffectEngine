#include "DocumentJson.h"
#include "EffectDocument.h"
#include <yyjson.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <initializer_list>
#include <limits>
#include <memory>
#include <optional>
#include <string_view>
#include <type_traits>
#include <unordered_set>
#include <vector>

namespace GEE::Persistence::Private
{
	using namespace GEE::Core;

	namespace
	{
		std::string_view Text(yyjson_val* Value)
		{
			if (!yyjson_is_str(Value))
			{
				return {};
			}
			return {yyjson_get_str(Value), yyjson_get_len(Value)};
		}

		// 参照は解析中のDOMだけを指し、結果の文字列には必ずコピーする。
		class FDocumentJsonReader
		{
		public:
			std::expected<FEffectDocument, FDocumentError> Read(yyjson_val* Root)
			{
				FEffectDocument Document;
				if (!yyjson_is_obj(Root))
				{
					return std::unexpected(Error);
				}
				if (!HasUniqueMembers(Root))
				{
					return std::unexpected(Error);
				}
				if (!CanReadField(Root, "version", Document.FormatVersion))
				{
					return std::unexpected(Error);
				}
				if (Document.FormatVersion != 1)
				{
					return std::unexpected(
					    FDocumentError{EDocumentError::UnsupportedVersion, "/version", "未対応の形式版です"});
				}
				if (!CanRead(Root, Document))
				{
					return std::unexpected(Error);
				}
				return Document;
			}

			template<typename T>
			std::expected<T, FDocumentError> ReadElement(yyjson_val* Root)
			{
				T Element{};
				if (!CanRead(Root, Element))
				{
					return std::unexpected(Error);
				}
				return Element;
			}

		private:
			FDocumentError Error{EDocumentError::InvalidStructure, "", "必須項目、型または値が不正です"};

			bool HasUniqueMembers(yyjson_val* Object)
			{
				std::unordered_set<std::string_view> Names;
				yyjson_obj_iter Iter = yyjson_obj_iter_with(Object);
				while (yyjson_val* Key = yyjson_obj_iter_next(&Iter))
				{
					if (!Names.insert(Text(Key)).second)
					{
						Error = {EDocumentError::DuplicateMember, Error.Location + "/" + std::string(Text(Key)),
						         "項目が重複しています"};
						return false;
					}
				}
				return true;
			}

			bool HasMembers(yyjson_val* Object, std::initializer_list<std::string_view> Allowed)
			{
				if (!yyjson_is_obj(Object) || !HasUniqueMembers(Object))
				{
					return false;
				}
				yyjson_obj_iter Iter = yyjson_obj_iter_with(Object);
				while (yyjson_val* Key = yyjson_obj_iter_next(&Iter))
				{
					if (std::ranges::find(Allowed, Text(Key)) == Allowed.end())
					{
						Error.Location += "/";
						Error.Location += Text(Key);
						Error.Reason = "未対応の項目です";
						return false;
					}
				}
				return true;
			}

			template <typename T> bool CanReadField(yyjson_val* Object, const char* Name, T& Out)
			{
				const std::size_t Length = Error.Location.size();
				Error.Location += "/";
				Error.Location += Name;
				if (!CanRead(yyjson_obj_get(Object, Name), Out))
				{
					return false;
				}
				Error.Location.resize(Length);
				return true;
			}

			template <typename T> bool CanRead(yyjson_val* Value, std::optional<T>& Out)
			{
				return !Value || CanRead(Value, Out.emplace());
			}

			bool CanRead(yyjson_val* Value, std::string& Out)
			{
				if (!yyjson_is_str(Value))
				{
					return false;
				}
				Out = Text(Value);
				return true;
			}

			bool CanRead(yyjson_val* Value, bool& bOut)
			{
				if (!yyjson_is_bool(Value))
				{
					return false;
				}
				bOut = yyjson_get_bool(Value);
				return true;
			}

			bool CanRead(yyjson_val* Value, double& Out)
			{
				if (!yyjson_is_num(Value))
				{
					return false;
				}
				Out = yyjson_get_num(Value);
				return std::isfinite(Out);
			}

			bool CanRead(yyjson_val* Value, std::uint32_t& Out)
			{
				if (!yyjson_is_uint(Value) || yyjson_get_uint(Value) > std::numeric_limits<std::uint32_t>::max())
				{
					return false;
				}
				Out = static_cast<std::uint32_t>(yyjson_get_uint(Value));
				return true;
			}

			template <typename T> bool CanReadElements(yyjson_val* Value, T& Out)
			{
				yyjson_arr_iter Iter = yyjson_arr_iter_with(Value);
				std::size_t Index = 0;
				while (yyjson_val* Item = yyjson_arr_iter_next(&Iter))
				{
					const std::size_t Length = Error.Location.size();
					Error.Location += "/" + std::to_string(Index);
					if (!CanRead(Item, Out[Index]))
					{
						return false;
					}
					Error.Location.resize(Length);
					++Index;
				}
				return true;
			}

			template <typename T, std::size_t Size> bool CanRead(yyjson_val* Value, std::array<T, Size>& Out)
			{
				return yyjson_arr_size(Value) == Size && CanReadElements(Value, Out);
			}

			template <typename T> bool CanRead(yyjson_val* Value, std::vector<T>& Out)
			{
				if (!yyjson_is_arr(Value))
				{
					return false;
				}
				Out.resize(yyjson_arr_size(Value));
				return CanReadElements(Value, Out);
			}

			bool CanRead(yyjson_val* Value, FDocumentId& Out)
			{
				return CanRead(Value, Out.Value);
			}

			bool CanRead(yyjson_val* Value, FLayerId& Out)
			{
				return CanRead(Value, Out.Value);
			}

			bool CanRead(yyjson_val* Value, FAssetId& Out)
			{
				return CanRead(Value, Out.Value);
			}

			bool CanRead(yyjson_val* Value, FKeyId& Out)
			{
				return CanRead(Value, Out.Value);
			}

			bool CanRead(yyjson_val* Value, EAssetKind& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "image")
				{
					Out = EAssetKind::Image;
					return true;
				}
				if (Name == "mesh")
				{
					Out = EAssetKind::Mesh;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FEffectAsset& Out)
			{
				return HasMembers(Value, {"id", "name", "kind", "path"}) &&
				       CanReadField(Value, "id", Out.AssetId) && CanReadField(Value, "name", Out.Name) &&
				       CanReadField(Value, "kind", Out.Kind) && CanReadField(Value, "path", Out.RelativePath);
			}

			bool CanRead(yyjson_val* Value, ETimeAxis& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "seconds")
				{
					Out = ETimeAxis::Seconds;
					return true;
				}
				if (Name == "life")
				{
					Out = ETimeAxis::LifeRatio;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, EInterpolationMode& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "hold")
				{
					Out = EInterpolationMode::Hold;
					return true;
				}
				if (Name == "linear")
				{
					Out = EInterpolationMode::Linear;
					return true;
				}
				if (Name == "bezier")
				{
					Out = EInterpolationMode::Bezier;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FEffectKey& Out)
			{
				return HasMembers(Value, {"id", "time", "value", "interpolation", "handles"}) &&
				       CanReadField(Value, "id", Out.KeyId) && CanReadField(Value, "time", Out.Time) &&
				       CanReadField(Value, "value", Out.Value) &&
				       CanReadField(Value, "interpolation", Out.Interpolation) &&
				       CanReadField(Value, "handles", Out.Handles);
			}

			bool CanRead(yyjson_val* Value, FEffectTrack& Out)
			{
				return HasMembers(Value, {"property", "axis", "keys"}) &&
				       CanReadField(Value, "property", Out.PropertyId) &&
				       CanReadField(Value, "axis", Out.TimeAxis) && CanReadField(Value, "keys", Out.Keys);
			}

			bool CanRead(yyjson_val* Value, FEffectTransform& Out)
			{
				return HasMembers(Value, {"position", "rotation", "scale"}) &&
				       CanReadField(Value, "position", Out.PositionMeters) &&
				       CanReadField(Value, "rotation", Out.RotationDegrees) &&
				       CanReadField(Value, "scale", Out.Scale);
			}

			bool CanRead(yyjson_val* Value, FPointRegion&)
			{
				return HasMembers(Value, {"kind"});
			}

			bool CanRead(yyjson_val* Value, FCircleRegion& Out)
			{
				return HasMembers(Value, {"kind", "radius"}) && CanReadField(Value, "radius", Out.RadiusMeters);
			}

			bool CanRead(yyjson_val* Value, FSphereRegion& Out)
			{
				return HasMembers(Value, {"kind", "radius"}) && CanReadField(Value, "radius", Out.RadiusMeters);
			}

			bool CanRead(yyjson_val* Value, FPlaneRegion& Out)
			{
				return HasMembers(Value, {"kind", "extent"}) && CanReadField(Value, "extent", Out.ExtentMeters);
			}

			bool CanRead(yyjson_val* Value, FConeRegion& Out)
			{
				return HasMembers(Value, {"kind", "radius", "height"}) &&
				       CanReadField(Value, "radius", Out.RadiusMeters) &&
				       CanReadField(Value, "height", Out.HeightMeters);
			}

			bool CanRead(yyjson_val* Value, FEmissionRegion& Out)
			{
				const std::string_view Name = Text(yyjson_obj_get(Value, "kind"));
				if (Name == "point")
				{
					return CanRead(Value, Out.emplace<FPointRegion>());
				}
				if (Name == "circle")
				{
					return CanRead(Value, Out.emplace<FCircleRegion>());
				}
				if (Name == "sphere")
				{
					return CanRead(Value, Out.emplace<FSphereRegion>());
				}
				if (Name == "plane")
				{
					return CanRead(Value, Out.emplace<FPlaneRegion>());
				}
				if (Name == "cone")
				{
					return CanRead(Value, Out.emplace<FConeRegion>());
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, EDirection& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "radial")
				{
					Out = EDirection::Radial;
					return true;
				}
				if (Name == "up")
				{
					Out = EDirection::Up;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, EEmissionSpace& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "follow")
				{
					Out = EEmissionSpace::Follow;
					return true;
				}
				if (Name == "world")
				{
					Out = EEmissionSpace::World;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FSingleEmission&)
			{
				return HasMembers(Value, {"mode"});
			}

			bool CanRead(yyjson_val* Value, FBurstEmission& Out)
			{
				return HasMembers(Value, {"mode", "count", "region", "life", "speed", "direction", "space"}) &&
				       CanReadField(Value, "count", Out.BurstCount) && CanReadField(Value, "region", Out.Region) &&
				       CanReadField(Value, "life", Out.LifeSeconds) &&
				       CanReadField(Value, "speed", Out.SpeedMetersPerSecond) &&
				       CanReadField(Value, "direction", Out.Direction) && CanReadField(Value, "space", Out.Space);
			}

			bool CanRead(yyjson_val* Value, FRateEmission& Out)
			{
				return HasMembers(Value, {"mode", "rate", "region", "life", "speed", "direction", "space"}) &&
				       CanReadField(Value, "rate", Out.ParticlesPerSecond) &&
				       CanReadField(Value, "region", Out.Region) && CanReadField(Value, "life", Out.LifeSeconds) &&
				       CanReadField(Value, "speed", Out.SpeedMetersPerSecond) &&
				       CanReadField(Value, "direction", Out.Direction) && CanReadField(Value, "space", Out.Space);
			}

			bool CanRead(yyjson_val* Value, FEmission& Out)
			{
				const std::string_view Name = Text(yyjson_obj_get(Value, "mode"));
				if (Name == "single")
				{
					return CanRead(Value, Out.emplace<FSingleEmission>());
				}
				if (Name == "burst")
				{
					return CanRead(Value, Out.emplace<FBurstEmission>());
				}
				if (Name == "rate")
				{
					return CanRead(Value, Out.emplace<FRateEmission>());
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FEffectMotion& Out)
			{
				return HasMembers(Value, {"acceleration", "drag", "spin", "amplitude", "frequency", "offset",
				                          "rotation", "scale", "path", "progress"}) &&
				       CanReadField(Value, "acceleration", Out.Acceleration) &&
				       CanReadField(Value, "drag", Out.Drag) &&
				       CanReadField(Value, "spin", Out.SpinDegreesPerSecond) &&
				       CanReadField(Value, "amplitude", Out.AmplitudeMeters) &&
				       CanReadField(Value, "frequency", Out.FrequencyHz) &&
				       CanReadField(Value, "offset", Out.OffsetMeters) &&
				       CanReadField(Value, "rotation", Out.RotationDegrees) &&
				       CanReadField(Value, "scale", Out.Scale) && CanReadField(Value, "path", Out.Path) &&
				       CanReadField(Value, "progress", Out.Progress);
			}

			bool CanRead(yyjson_val* Value, EArcKind& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "circle")
				{
					Out = EArcKind::Circle;
					return true;
				}
				if (Name == "ring")
				{
					Out = EArcKind::Ring;
					return true;
				}
				if (Name == "sector")
				{
					Out = EArcKind::Sector;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FArcShape& Out)
			{
				return HasMembers(Value, {"kind", "radius", "width", "angle", "trim", "copies"}) &&
				       CanReadField(Value, "kind", Out.Kind) && CanReadField(Value, "radius", Out.RadiusMeters) &&
				       CanReadField(Value, "width", Out.WidthMeters) &&
				       CanReadField(Value, "angle", Out.AngleDegrees) && CanReadField(Value, "trim", Out.Trim) &&
				       CanReadField(Value, "copies", Out.Copies);
			}

			bool CanRead(yyjson_val* Value, ELineKind& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "line")
				{
					Out = ELineKind::Line;
					return true;
				}
				if (Name == "polyline")
				{
					Out = ELineKind::Polyline;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FLineShape& Out)
			{
				return HasMembers(Value, {"kind", "points", "width", "trim", "copies"}) &&
				       CanReadField(Value, "kind", Out.Kind) && CanReadField(Value, "points", Out.Points) &&
				       CanReadField(Value, "width", Out.WidthMeters) && CanReadField(Value, "trim", Out.Trim) &&
				       CanReadField(Value, "copies", Out.Copies);
			}

			bool CanRead(yyjson_val* Value, EFacing& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "camera")
				{
					Out = EFacing::Camera;
					return true;
				}
				if (Name == "fixed")
				{
					Out = EFacing::Fixed;
					return true;
				}
				if (Name == "velocity")
				{
					Out = EFacing::Velocity;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FPlaneShape& Out)
			{
				return HasMembers(Value, {"kind", "facing", "stretch"}) &&
				       CanReadField(Value, "facing", Out.Facing) && CanReadField(Value, "stretch", Out.Stretch);
			}

			bool CanRead(yyjson_val* Value, ESolidKind& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "sphere")
				{
					Out = ESolidKind::Sphere;
					return true;
				}
				if (Name == "cylinder")
				{
					Out = ESolidKind::Cylinder;
					return true;
				}
				if (Name == "cone")
				{
					Out = ESolidKind::Cone;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FSolidShape& Out)
			{
				return HasMembers(Value, {"kind"}) && CanReadField(Value, "kind", Out.Kind);
			}

			bool CanRead(yyjson_val* Value, FMeshShape& Out)
			{
				return HasMembers(Value, {"kind", "asset"}) && CanReadField(Value, "asset", Out.AssetId);
			}

			bool CanRead(yyjson_val* Value, FRibbonPath& Out)
			{
				return HasMembers(Value, {"mode", "points", "trim"}) &&
				       CanReadField(Value, "points", Out.Points) && CanReadField(Value, "trim", Out.Trim);
			}

			bool CanRead(yyjson_val* Value, FRibbonEnds& Out)
			{
				return HasMembers(Value, {"mode", "start", "end", "jitter"}) &&
				       CanReadField(Value, "start", Out.StartLayerId) &&
				       CanReadField(Value, "end", Out.EndLayerId) &&
				       CanReadField(Value, "jitter", Out.JitterMeters);
			}

			bool CanRead(yyjson_val* Value, EHistoryLimit& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "seconds")
				{
					Out = EHistoryLimit::Seconds;
					return true;
				}
				if (Name == "meters")
				{
					Out = EHistoryLimit::Meters;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FRibbonHistory& Out)
			{
				return HasMembers(Value, {"mode", "target", "limit", "amount"}) &&
				       CanReadField(Value, "target", Out.TargetLayerId) &&
				       CanReadField(Value, "limit", Out.Limit) && CanReadField(Value, "amount", Out.Amount);
			}

			bool CanRead(yyjson_val* Value, FRibbonSource& Out)
			{
				const std::string_view Name = Text(yyjson_obj_get(Value, "mode"));
				if (Name == "path")
				{
					return CanRead(Value, Out.emplace<FRibbonPath>());
				}
				if (Name == "ends")
				{
					return CanRead(Value, Out.emplace<FRibbonEnds>());
				}
				if (Name == "history")
				{
					return CanRead(Value, Out.emplace<FRibbonHistory>());
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, ERibbonUV& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "stretch")
				{
					Out = ERibbonUV::Stretch;
					return true;
				}
				if (Name == "repeat")
				{
					Out = ERibbonUV::Repeat;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FRibbonShape& Out)
			{
				return HasMembers(Value, {"kind", "width", "uv", "fade", "source"}) &&
				       CanReadField(Value, "width", Out.WidthMeters) && CanReadField(Value, "uv", Out.UV) &&
				       CanReadField(Value, "fade", Out.Fade) && CanReadField(Value, "source", Out.Source);
			}

			bool CanRead(yyjson_val* Value, FEffectShape& Out)
			{
				const std::string_view Name = Text(yyjson_obj_get(Value, "kind"));
				if (Name == "circle" || Name == "ring" || Name == "sector")
				{
					return CanRead(Value, Out.emplace<FArcShape>());
				}
				if (Name == "line" || Name == "polyline")
				{
					return CanRead(Value, Out.emplace<FLineShape>());
				}
				if (Name == "plane")
				{
					return CanRead(Value, Out.emplace<FPlaneShape>());
				}
				if (Name == "sphere" || Name == "cylinder" || Name == "cone")
				{
					return CanRead(Value, Out.emplace<FSolidShape>());
				}
				if (Name == "mesh")
				{
					return CanRead(Value, Out.emplace<FMeshShape>());
				}
				if (Name == "ribbon")
				{
					return CanRead(Value, Out.emplace<FRibbonShape>());
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FDissolveSettings& Out)
			{
				return HasMembers(Value, {"noise", "threshold", "edge", "edgeColor"}) &&
				       CanReadField(Value, "noise", Out.NoiseId) &&
				       CanReadField(Value, "threshold", Out.Threshold) && CanReadField(Value, "edge", Out.Edge) &&
				       CanReadField(Value, "edgeColor", Out.EdgeColor);
			}

			bool CanRead(yyjson_val* Value, FSpriteSheet& Out)
			{
				return HasMembers(Value, {"columns", "rows", "start", "count", "fps", "loop"}) &&
				       CanReadField(Value, "columns", Out.Columns) && CanReadField(Value, "rows", Out.Rows) &&
				       CanReadField(Value, "start", Out.StartFrameIndex) &&
				       CanReadField(Value, "count", Out.FrameCount) &&
				       CanReadField(Value, "fps", Out.FramesPerSecond) && CanReadField(Value, "loop", Out.bLoop);
			}

			bool CanRead(yyjson_val* Value, EBlendMode& Out)
			{
				const std::string_view Name = Text(Value);
				if (Name == "alpha")
				{
					Out = EBlendMode::Alpha;
					return true;
				}
				if (Name == "add")
				{
					Out = EBlendMode::Additive;
					return true;
				}
				return false;
			}

			bool CanRead(yyjson_val* Value, FEffectSurface& Out)
			{
				return HasMembers(Value, {"color", "opacity", "emission", "blend", "uvSpeed", "uvSpin", "image",
				                          "mask", "dissolve", "sheet"}) &&
				       CanReadField(Value, "color", Out.Color) && CanReadField(Value, "opacity", Out.Opacity) &&
				       CanReadField(Value, "emission", Out.Emission) && CanReadField(Value, "blend", Out.Blend) &&
				       CanReadField(Value, "uvSpeed", Out.UVSpeed) && CanReadField(Value, "uvSpin", Out.UVSpin) &&
				       CanReadField(Value, "image", Out.ImageId) && CanReadField(Value, "mask", Out.MaskId) &&
				       CanReadField(Value, "dissolve", Out.Dissolve) && CanReadField(Value, "sheet", Out.Sheet);
			}

			bool CanRead(yyjson_val* Value, FEffectLayer& Out)
			{
				return HasMembers(Value, {"id", "name", "visible", "parent", "start", "end", "period", "transform",
				                          "emit", "motion", "shape", "surface", "tracks"}) &&
				       CanReadField(Value, "id", Out.LayerId) && CanReadField(Value, "name", Out.Name) &&
				       CanReadField(Value, "visible", Out.bIsVisible) &&
				       CanReadField(Value, "parent", Out.ParentLayerId) &&
				       CanReadField(Value, "start", Out.StartTimeSeconds) &&
				       CanReadField(Value, "end", Out.EndTimeSeconds) &&
				       CanReadField(Value, "period", Out.PeriodSeconds) &&
				       CanReadField(Value, "transform", Out.Transform) &&
				       CanReadField(Value, "emit", Out.Emission) && CanReadField(Value, "motion", Out.Motion) &&
				       CanReadField(Value, "shape", Out.Shape) && CanReadField(Value, "surface", Out.Surface) &&
				       CanReadField(Value, "tracks", Out.Tracks);
			}

			bool CanRead(yyjson_val* Value, FEffectDocument& Out)
			{
				return HasMembers(Value, {"version", "id", "name", "duration", "fps", "resolution", "seed",
				                          "assets", "layers"}) &&
				       CanReadField(Value, "version", Out.FormatVersion) &&
				       CanReadField(Value, "id", Out.DocumentId) && CanReadField(Value, "name", Out.Name) &&
				       CanReadField(Value, "duration", Out.DurationSeconds) &&
				       CanReadField(Value, "fps", Out.FramesPerSecond) &&
				       CanReadField(Value, "resolution", Out.Resolution) &&
				       CanReadField(Value, "seed", Out.Seed) && CanReadField(Value, "assets", Out.Assets) &&
				       CanReadField(Value, "layers", Out.Layers);
			}
		};
	}

	template<typename T>
	static std::expected<T, FDocumentError> ParseJson(const std::string& Bytes)
	{
		yyjson_read_err Error{};
		// 非破壊モードでは yyjson が入力を複製する。可変ポインターは in-situ と共通の API のため。
		std::unique_ptr<yyjson_doc, decltype(&yyjson_doc_free)> Doc(
		    yyjson_read_opts(const_cast<char*>(Bytes.data()), Bytes.size(), YYJSON_READ_NOFLAG, nullptr, &Error),
		    yyjson_doc_free);
		if (!Doc)
		{
			return std::unexpected(FDocumentError{EDocumentError::Syntax, std::to_string(Error.pos),
			                                      Error.msg ? Error.msg : "JSONの解析に失敗しました"});
		}
		if constexpr (std::is_same_v<T, FEffectDocument>)
		{
			return FDocumentJsonReader{}.Read(yyjson_doc_get_root(Doc.get()));
		}
		else
		{
			return FDocumentJsonReader{}.ReadElement<T>(yyjson_doc_get_root(Doc.get()));
		}
	}

	std::expected<FEffectDocument, FDocumentError> ReadDocumentJson(const std::string& Bytes)
	{
		return ParseJson<FEffectDocument>(Bytes);
	}
}

namespace GEE::Persistence
{
	std::expected<Core::FEffectLayer, FDocumentError> ReadLayerJson(const std::string& Bytes)
	{
		return Private::ParseJson<Core::FEffectLayer>(Bytes);
	}

	std::expected<Core::FEffectKey, FDocumentError> ReadKeyJson(const std::string& Bytes)
	{
		return Private::ParseJson<Core::FEffectKey>(Bytes);
	}
}
