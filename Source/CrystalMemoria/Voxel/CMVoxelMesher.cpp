#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

namespace CMVoxelMesher
{
	void Build(const FCMVoxelGrid& G, float VS, const FVector& Origin, FCMMeshData& Out)
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const int32 Dims[3] = { G.SX, G.SY, G.SZ };

		// For each axis d and each side (back/front), sweep slices.
		TArray<int32> Mask;
		for (int32 D = 0; D < 3; ++D)
		{
			const int32 U = (D + 1) % 3;
			const int32 V = (D + 2) % 3;
			Mask.SetNumUninitialized(Dims[U] * Dims[V]);

			for (int32 Side = 0; Side < 2; ++Side)
			{
				const int32 Step = Side == 0 ? -1 : 1;
				FVector Normal(0); Normal[D] = (float)Step;

				for (int32 Slice = 0; Slice < Dims[D]; ++Slice)
				{
					// Build mask: color of voxel whose face toward Step is exposed.
					int32 N = 0;
					int32 P[3];
					for (int32 J = 0; J < Dims[V]; ++J)
					{
						for (int32 I = 0; I < Dims[U]; ++I, ++N)
						{
							P[D] = Slice; P[U] = I; P[V] = J;
							const uint8 A = G.Get(P[0], P[1], P[2]);
							int32 Q[3] = { P[0], P[1], P[2] }; Q[D] += Step;
							const uint8 B = G.Get(Q[0], Q[1], Q[2]);
							Mask[N] = (A != 0 && B == 0) ? A : 0;
						}
					}

					// Greedy merge rectangles.
					N = 0;
					for (int32 J = 0; J < Dims[V]; ++J)
					{
						for (int32 I = 0; I < Dims[U];)
						{
							const int32 C = Mask[N];
							if (C == 0) { ++I; ++N; continue; }

							int32 W = 1;
							while (I + W < Dims[U] && Mask[N + W] == C) { ++W; }
							int32 H = 1;
							bool bDone = false;
							while (J + H < Dims[V])
							{
								for (int32 K = 0; K < W; ++K)
								{
									if (Mask[N + K + H * Dims[U]] != C) { bDone = true; break; }
								}
								if (bDone) break;
								++H;
							}

							// Emit quad.
							float Base[3];
							Base[D] = (float)(Slice + (Side == 1 ? 1 : 0));
							Base[U] = (float)I;
							Base[V] = (float)J;
							FVector DU(0), DV(0);
							DU[U] = (float)W; DV[V] = (float)H;
							const FVector P0 = Origin + FVector(Base[0], Base[1], Base[2]) * VS;
							const FVector P1 = P0 + DU * VS;
							const FVector P2 = P0 + (DU + DV) * VS;
							const FVector P3 = P0 + DV * VS;

							const int32 VI = Out.Vertices.Num();
							Out.Vertices.Add(P0); Out.Vertices.Add(P1); Out.Vertices.Add(P2); Out.Vertices.Add(P3);
							for (int32 K = 0; K < 4; ++K)
							{
								Out.Normals.Add(Normal);
								Out.Colors.Add(Pal.IsValidIndex(C) ? Pal[C] : FLinearColor::White);
							}
							Out.UVs.Add(FVector2D(0, 0)); Out.UVs.Add(FVector2D(W, 0));
							Out.UVs.Add(FVector2D(W, H)); Out.UVs.Add(FVector2D(0, H));

							// Winding: Unreal's front-face normal for triangle (A,B,C) is (B-C)x(A-C), i.e. the
							// opposite of the math cross (B-A)x(C-A). So when (P1-P0)x(P3-P0) points along the
							// face normal, emit the reversed order; otherwise the forward order.
							const FVector Cross = FVector::CrossProduct(P1 - P0, P3 - P0);
							if (FVector::DotProduct(Cross, Normal) > 0.f)
							{
								Out.Triangles.Append({ VI, VI + 2, VI + 1, VI, VI + 3, VI + 2 });
							}
							else
							{
								Out.Triangles.Append({ VI, VI + 1, VI + 2, VI, VI + 2, VI + 3 });
							}

							for (int32 HH = 0; HH < H; ++HH)
								for (int32 K = 0; K < W; ++K)
									Mask[N + K + HH * Dims[U]] = 0;

							I += W; N += W;
						}
					}
				}
			}
		}
	}

	void BuildSection(UProceduralMeshComponent* Comp, int32 Section, const FCMVoxelGrid& Grid,
		float VoxelSize, const FVector& Origin, bool bCollision, UMaterialInterface* Material)
	{
		if (!Comp) return;
		FCMMeshData Data;
		Build(Grid, VoxelSize, Origin, Data);
		if (Data.IsEmpty())
		{
			Comp->ClearMeshSection(Section);
			return;
		}
		TArray<FProcMeshTangent> Tangents;
		Comp->CreateMeshSection_LinearColor(Section, Data.Vertices, Data.Triangles, Data.Normals, Data.UVs,
			Data.Colors, Tangents, bCollision);
		if (Material) { Comp->SetMaterial(Section, Material); }
	}
}
