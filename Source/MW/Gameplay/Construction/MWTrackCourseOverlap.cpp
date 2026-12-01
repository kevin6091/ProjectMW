#include "Gameplay/Construction/MWTrackCourseOverlap.h"

#include "Chaos/TriangleMeshImplicitObject.h"
#include "Algo/AnyOf.h"
#include "Data/MWTrackDefinitionData.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Gameplay/Track/MWTrackRuntimeSettings.h"
#include "Gameplay/Track/MWTrackRuntimeSubsystem.h"
#include "Intersection/IntrTriangle2Triangle2.h"
#include "PhysicsEngine/BodySetup.h"
#include "ProfilingDebugging/CpuProfilerTrace.h"

namespace
{
using UE::Geometry::FIntrTriangle2Triangle2d;
using UE::Geometry::FTriangle2d;

struct FTrackSurface
{
	FTriangle2d Footprint;
	FVector Anchor;
	FVector Normal;
	FBox Bounds;

	double HeightAt(const FVector2D& Point) const
	{
		return Anchor.Z - (Normal.X * (Point.X - Anchor.X) + Normal.Y * (Point.Y - Anchor.Y)) / Normal.Z;
	}
};

struct FWorldShape
{
	const UBodySetup* Body = nullptr;
	FVector BoxExtent = FVector::ZeroVector;
	FTransform Pose;
	FBox Bounds;
};

using FSurfaceList = TArray<FTrackSurface, TInlineAllocator<32>>;
using FOverlapPolygon = TArray<FVector2D, TInlineAllocator<12>>;

void AddSurface(const FVector& A, const FVector& B, const FVector& C, FSurfaceList& Out)
{
	const FVector Normal = FVector::CrossProduct(B - A, C - A);
	// 수직 벽은 수평 투영에 면적이 없다. 경사면은 원래 Z로 비교한다.
	if (FMath::IsNearlyZero(Normal.Z))
	{
		return;
	}
	const FVector2D P(A.X, A.Y), Q(B.X, B.Y), R(C.X, C.Y);
	FBox Bounds(A, A);
	Bounds += B;
	Bounds += C;
	Out.Add({Normal.Z > 0.0 ? FTriangle2d(P, Q, R) : FTriangle2d(P, R, Q), A, Normal, Bounds});
}

TArray<FWorldShape, TInlineAllocator<8>> ReadShapes(const FMWTrackDefinition& Definition, const FTransform& Pose)
{
	TArray<FWorldShape, TInlineAllocator<8>> Shapes;
	for (const FMWTrackShapeData& Shape : Definition.Shapes)
	{
		// 트리거와 움직이는 기믹은 설치 위치에서 고정된 노면이 아니다.
		if (Shape.Trigger != EMWTrackTrigger::None || Shape.MotionIndex != INDEX_NONE)
		{
			continue;
		}
		const FTransform World = Shape.Local * Pose;
		if (Shape.Shape == EMWTrackShape::Mesh && Shape.Mesh)
		{
			if (UBodySetup* Body = Shape.Mesh->GetBodySetup())
			{
				Body->CreatePhysicsMeshes();
				if (!Body->TriMeshGeometries.IsEmpty())
				{
					Shapes.Add({Body, FVector::ZeroVector, World, Shape.Mesh->GetBounds().GetBox().TransformBy(World)});
				}
			}
		}
		else if (Shape.Shape == EMWTrackShape::Box && Shape.Extent.GetMin() > UE_SMALL_NUMBER)
		{
			Shapes.Add({nullptr, Shape.Extent, World, FBox(-Shape.Extent, Shape.Extent).TransformBy(World)});
		}
	}
	return Shapes;
}

void ReadSurfaces(const FWorldShape& Shape, const FBox& Region, FSurfaceList& Out)
{
	if (Shape.Body)
	{
		const FBox Local = Region.InverseTransformBy(Shape.Pose);
		for (const auto& Mesh : Shape.Body->TriMeshGeometries)
		{
			if (Mesh)
			{
				Mesh->VisitTriangles(Chaos::FAABB3(Local.Min, Local.Max), Shape.Pose,
					[&Out](const Chaos::FTriangle& Triangle, int32, int32, int32, int32)
					{
						AddSurface(Triangle.GetVertex(0), Triangle.GetVertex(1), Triangle.GetVertex(2), Out);
					});
			}
		}
		return;
	}

	FVector Vertices[8];
	for (int32 Index = 0; Index < UE_ARRAY_COUNT(Vertices); ++Index)
	{
		Vertices[Index] = Shape.Pose.TransformPosition(Shape.BoxExtent * FVector(
			(Index & 1) ? 1.0 : -1.0, (Index & 2) ? 1.0 : -1.0, (Index & 4) ? 1.0 : -1.0));
	}
	constexpr int32 Faces[][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4},
		{2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
	for (const auto& Face : Faces)
	{
		AddSurface(Vertices[Face[0]], Vertices[Face[1]], Vertices[Face[2]], Out);
		AddSurface(Vertices[Face[0]], Vertices[Face[2]], Vertices[Face[3]], Out);
	}
}

FOverlapPolygon Clip(const FOverlapPolygon& Polygon, TFunctionRef<double(const FVector2D&)> Distance)
{
	FOverlapPolygon Result;
	if (Polygon.IsEmpty())
	{
		return Result;
	}
	FVector2D Previous = Polygon.Last();
	double PreviousDistance = Distance(Previous);
	for (const FVector2D& Current : Polygon)
	{
		const double CurrentDistance = Distance(Current);
		if ((CurrentDistance >= 0.0) != (PreviousDistance >= 0.0))
		{
			Result.Add(FMath::Lerp(Previous, Current, PreviousDistance / (PreviousDistance - CurrentDistance)));
		}
		if (CurrentDistance >= 0.0)
		{
			Result.Add(Current);
		}
		Previous = Current;
		PreviousDistance = CurrentDistance;
	}
	return Result;
}

bool HasArea(const FOverlapPolygon& Polygon)
{
	double TwiceArea = 0.0;
	for (int32 Index = 2; Index < Polygon.Num(); ++Index)
	{
		TwiceArea += FVector2D::CrossProduct(Polygon[Index - 1] - Polygon[0], Polygon[Index] - Polygon[0]);
	}
	return !FMath::IsNearlyZero(TwiceArea);
}

bool SurfacesOverlap(const FTrackSurface& A, const FTrackSurface& B, double HeightBand,
	const FTransform* Seam, double SeamDepth, double SeamHalfWidth)
{
	if (!A.Bounds.ExpandBy(FVector(0.0, 0.0, HeightBand)).Intersect(B.Bounds))
	{
		return false;
	}
	FIntrTriangle2Triangle2d Intersection(A.Footprint, B.Footprint);
	if (!Intersection.Find() || Intersection.Quantity < 3)
	{
		return false;
	}
	FOverlapPolygon Polygon;
	Polygon.Append(Intersection.Points, Intersection.Quantity);
	Polygon = Clip(Polygon, [&A, &B, HeightBand](const FVector2D& Point)
	{
		return HeightBand - (A.HeightAt(Point) - B.HeightAt(Point));
	});
	Polygon = Clip(Polygon, [&A, &B, HeightBand](const FVector2D& Point)
	{
		return HeightBand + (A.HeightAt(Point) - B.HeightAt(Point));
	});
	if (!Seam)
	{
		return HasArea(Polygon);
	}
	// 연결한 인접 조각은 포트 면 근처만 겹쳐도 된다. 같은 조각의 다른 부분까지 건너뛰면 U자 배치가 우회한다.
	const auto SeamSpace = [&A, Seam](const FVector2D& Point)
	{
		return Seam->InverseTransformPositionNoScale(FVector(Point.X, Point.Y, A.HeightAt(Point)));
	};
	return HasArea(Clip(Polygon, [&SeamSpace, SeamDepth](const FVector2D& Point)
	{
		return SeamSpace(Point).X - SeamDepth;
	})) || HasArea(Clip(Polygon, [&SeamSpace, SeamDepth](const FVector2D& Point)
	{
		return -SeamSpace(Point).X - SeamDepth;
	})) || HasArea(Clip(Polygon, [&SeamSpace, SeamHalfWidth](const FVector2D& Point)
	{
		return SeamSpace(Point).Y - SeamHalfWidth;
	})) || HasArea(Clip(Polygon, [&SeamSpace, SeamHalfWidth](const FVector2D& Point)
	{
		return -SeamSpace(Point).Y - SeamHalfWidth;
	}));
}
}

bool MWTrackCourseOverlap::Intersects(const UWorld& World, const TSoftClassPtr<AActor>& TrackClass, const FTransform& Pose,
	TConstArrayView<FMWPlacedTrack> PlacedTracks, const FMWOpenTrackEnd& End, const FMWPlacedTrack* PendingTail)
{
	TRACE_CPUPROFILER_EVENT_SCOPE(MWTrackCourseOverlap_Intersects);
	const auto* Runtime = World.GetSubsystem<UMWTrackRuntimeSubsystem>();
	const auto* Definition = Runtime ? Runtime->FindTrackDefinition(TrackClass) : nullptr;
	if (!Definition)
	{
		return false;
	}

	const auto& Settings = *GetDefault<UMWTrackRuntimeSettings>();
	const double HeightBand = FMath::Max(0.0, Settings.TrackOverlapHeightBand);
	const double SeamDepth = FMath::Max(0.0, Settings.TrackOverlapSeamDepth);
	const double SeamHalfWidth = FMath::Max(0.0, Settings.TrackOverlapSeamHalfWidth);
	const FVector VerticalMargin(0.0, 0.0, HeightBand);
	const auto CandidateShapes = ReadShapes(*Definition, Pose);
	const auto OverlapsPiece = [&](const FMWPlacedTrack& Piece)
	{
		const FMWTrackDefinition* Other = Runtime->FindTrackDefinition(Piece.TrackClass);
		if (!Other)
		{
			return false;
		}
		const FTransform* Seam = Piece.PieceId == End.Id.PieceId ? &End.WorldFrame : nullptr;
		const auto CourseShapes = ReadShapes(*Other, Piece.WorldTransform);
		for (const FWorldShape& A : CandidateShapes)
		{
			for (const FWorldShape& B : CourseShapes)
			{
				const FBox Region = A.Bounds.ExpandBy(VerticalMargin).Overlap(B.Bounds.ExpandBy(VerticalMargin));
				if (!Region.IsValid)
				{
					continue;
				}
				FSurfaceList SurfacesA, SurfacesB;
				ReadSurfaces(A, Region, SurfacesA);
				ReadSurfaces(B, Region, SurfacesB);
				for (const FTrackSurface& SA : SurfacesA)
				{
					for (const FTrackSurface& SB : SurfacesB)
					{
						if (SurfacesOverlap(SA, SB, HeightBand, Seam, SeamDepth, SeamHalfWidth))
						{
							return true;
						}
					}
				}
			}
		}
		return false;
	};
	return Algo::AnyOf(PlacedTracks, OverlapsPiece) || (PendingTail && OverlapsPiece(*PendingTail));
}


#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMWTrackCourseOverlapTest, "MW.Construction.CourseSurfaceOverlap",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FMWTrackCourseOverlapTest::RunTest(const FString& Parameters)
{
	constexpr double HeightBand = 18.0;
	constexpr double SeamDepth = 45.0;
	constexpr double SeamHalfWidth = 1000.0;
	FSurfaceList Surfaces;
	AddSurface({-800, -600, 0}, {800, -600, 0}, {0, 600, 0}, Surfaces);
	AddSurface({-60, -800, 0}, {60, -800, 0}, {0, 800, 0}, Surfaces);
	AddSurface({-60, -800, 250}, {60, -800, 250}, {0, 800, 250}, Surfaces);
	AddSurface({-60, -800, -250}, {60, -800, -250}, {0, 800, 250}, Surfaces);
	AddSurface({-30, -100, 0}, {30, -100, 0}, {0, 100, 0}, Surfaces);
	// 두 노면의 AABB는 만난다. 비어 있는 곡선 안쪽에서 삼각형은 떨어진다.
	AddSurface({630, 350, 0}, {830, 350, 0}, {630, 650, 0}, Surfaces);
	AddSurface({-30, -100, 0}, {600, -100, 0}, {0, 100, 0}, Surfaces);
	const FTransform Seam(FVector::ZeroVector);
	TestTrue(TEXT("Middle at the same height"), SurfacesOverlap(Surfaces[0], Surfaces[1], HeightBand, nullptr, SeamDepth, SeamHalfWidth));
	TestFalse(TEXT("Crossing at a different height"), SurfacesOverlap(Surfaces[0], Surfaces[2], HeightBand, nullptr, SeamDepth, SeamHalfWidth));
	TestTrue(TEXT("Ramp intersects between vertices"), SurfacesOverlap(Surfaces[0], Surfaces[3], HeightBand, nullptr, SeamDepth, SeamHalfWidth));
	TestFalse(TEXT("Touch at the connected seam"), SurfacesOverlap(Surfaces[0], Surfaces[4], HeightBand, &Seam, SeamDepth, SeamHalfWidth));
	TestFalse(TEXT("Empty space inside a curved footprint"), SurfacesOverlap(Surfaces[0], Surfaces[5], HeightBand, nullptr, SeamDepth, SeamHalfWidth));
	TestTrue(TEXT("Attached piece also crosses outside the seam"), SurfacesOverlap(Surfaces[0], Surfaces[6], HeightBand, &Seam, SeamDepth, SeamHalfWidth));
	return true;
}

#endif
