#include "MeshGeometry.h"
#include <QFile>
#include <QList>
#include <QString>
#include <array>
#include <cmath>
#include <numbers>

namespace GEE::Editor
{
	using Rendering::FPreviewVertex;

	FMeshVertices BuildSolid(Core::ESolidKind Kind)
	{
		constexpr int Slices = 32;
		const bool bSphere = Kind == Core::ESolidKind::Sphere;
		const bool bCone = Kind == Core::ESolidKind::Cone;
		const int Rows = bSphere ? 16 : 1;
		FMeshVertices Result;
		const auto Vertex = [&](int Column, int Row)
		{
			const float U = float(Column) / Slices;
			const float V = float(Row) / float(Rows);
			const float Longitude = 2 * std::numbers::pi_v<float> * (Column == Slices ? 0 : U);
			const float Latitude = (.5f - V) * std::numbers::pi_v<float>;
			const float Radius = bSphere ? (Row == 0 || Row == Rows ? 0.f : .5f * std::cos(Latitude)) :
			                     bCone ? .5f * V : .5f;
			return FPreviewVertex{{Radius * std::sin(Longitude), bSphere ? .5f * std::sin(Latitude) : .5f - V,
			                       Radius * std::cos(Longitude)}, {U, V}};
		};
		const auto Cap = [&](FPreviewVertex A, FPreviewVertex B)
		{
			A.UV = {.5f + A.Position[0], .5f + A.Position[2]};
			B.UV = {.5f + B.Position[0], .5f + B.Position[2]};
			Result.insert(Result.end(), {FPreviewVertex{{0, A.Position[1], 0}, {.5f, .5f}}, A, B});
		};
		for (int I = 0; I < Slices; ++I)
		{
			for (int J = 0; J < Rows; ++J)
			{
				const FPreviewVertex A = Vertex(I, J);
				const FPreviewVertex B = Vertex(I + 1, J);
				const FPreviewVertex C = Vertex(I, J + 1);
				const FPreviewVertex D = Vertex(I + 1, J + 1);
				if (J > 0 || (!bSphere && !bCone))
				{
					Result.insert(Result.end(), {A, C, B});
				}
				if (!bSphere || J + 1 < Rows)
				{
					Result.insert(Result.end(), {B, C, D});
				}
				if (!bSphere)
				{
					Cap(D, C);
					if (!bCone)
					{
						Cap(A, B);
					}
				}
			}
		}
		return Result;
	}

	namespace
	{
		template <std::size_t N>
		bool ReadVector(const QList<QByteArray>& Parts, std::array<float, N>& OutValue)
		{
			if (Parts.size() != qsizetype(N + 1))
			{
				return false;
			}
			for (std::size_t I = 0; I < N; ++I)
			{
				bool bOk = false;
				OutValue[I] = Parts[qsizetype(I + 1)].toFloat(&bOk);
				if (!bOk || !std::isfinite(OutValue[I]))
				{
					return false;
				}
			}
			return true;
		}

		// OBJの正数は1起点、負数は定義済みの末尾から数える。
		std::size_t ResolveIndex(const QByteArray& Text, std::size_t Count)
		{
			const int Index = Text.toInt();
			if (Index > 0)
			{
				return std::size_t(Index - 1);
			}
			const std::size_t Offset = std::size_t(-std::int64_t(Index));
			return Offset <= Count ? Count - Offset : Count;
		}
	}

	FMeshVertices ReadMesh(const QString& Path)
	{
		QFile File(Path);
		if (!File.open(QIODevice::ReadOnly))
		{
			return {};
		}
		std::vector<std::array<float, 3>> Positions;
		std::vector<std::array<float, 2>> UVs;
		std::size_t Normals = 0;
		FMeshVertices Result;
		while (!File.atEnd())
		{
			const QByteArray Line = File.readLine().split('#').first().simplified();
			if (Line.isEmpty())
			{
				continue;
			}
			const QList<QByteArray> Parts = Line.split(' ');
			const QByteArray& Tag = Parts.first();
			if (Tag == "v")
			{
				if (!ReadVector(Parts, Positions.emplace_back()))
				{
					return {};
				}
			}
			else if (Tag == "vt")
			{
				if (!ReadVector(Parts, UVs.emplace_back()))
				{
					return {};
				}
				UVs.back()[1] = 1 - UVs.back()[1];
			}
			else if (Tag == "vn")
			{
				std::array<float, 3> Normal;
				if (!ReadVector(Parts, Normal))
				{
					return {};
				}
				++Normals;
			}
			else if (Tag == "f" && Parts.size() == 4)
			{
				for (int I = 1; I <= 3; ++I)
				{
					const QList<QByteArray> Face = Parts[I].split('/');
					if (Face.size() < 2 || Face.size() > 3 ||
					    (Face.size() == 3 && ResolveIndex(Face[2], Normals) >= Normals))
					{
						return {};
					}
					const std::size_t Point = ResolveIndex(Face[0], Positions.size());
					const std::size_t UV = ResolveIndex(Face[1], UVs.size());
					if (Point >= Positions.size() || UV >= UVs.size())
					{
						return {};
					}
					Result.push_back({Positions[Point], UVs[UV]});
				}
			}
			else if (Tag != "s" && !((Tag == "o" || Tag == "g") && Result.empty()))
			{
				return {};
			}
		}
		if (File.error() != QFileDevice::NoError)
		{
			return {};
		}
		return Result;
	}
}
