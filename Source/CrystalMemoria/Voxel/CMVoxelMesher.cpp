#include "Voxel/CMVoxelMesher.h"
#include "ProceduralMeshComponent.h"
#include "Materials/MaterialInterface.h"

namespace CMVoxelMesher
{
	void Build(const FCMVoxelGrid& G, float VS, const FVector& Origin, FCMMeshData& Out)
	{
		Build(G, VS, Origin, Out, true);
	}

	void Build(const FCMVoxelGrid& G, float VS, const FVector& Origin, FCMMeshData& Out, bool bEdgesAtBounds)
	{
		Build(G, VS, Origin, Out, bEdgesAtBounds, nullptr);
	}

	void Build(const FCMVoxelGrid& G, float VS, const FVector& Origin, FCMMeshData& Out, bool bEdgesAtBounds, const FHiddenBounds* Hidden)
	{
		const TArray<FLinearColor>& Pal = CMPal::LinearColors();
		const int32 Dims[3] = { G.SX, G.SY, G.SZ };
		// Hand-built geometry may already sit in Out without the voxel-look channels: line them up first.
		Out.PadExtras();

		// Whether the cell beside a face (in the face's plane) is open air, so the face ends in an
		// outer cube edge there. Outside the grid counts as air only when bEdgesAtBounds.
		auto Open = [&G, bEdgesAtBounds](const int32 P[3]) -> bool
		{
			if (!G.InBounds(P[0], P[1], P[2])) { return bEdgesAtBounds; }
			return G.Get(P[0], P[1], P[2]) == 0;
		};

		// For each axis d and each side (back/front), sweep slices.
		// Mask entry: palette index in the low 8 bits, the cell's outer-edge bits (-U, +U, -V, +V)
		// above. Only cells with the same color and the same edges merge, so every merged quad's
		// border is either all outer edge or none, and the material can draw the highlight.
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
							if (A == 0 || B != 0) { Mask[N] = 0; continue; }
							// Terrain: a face onto the neighbour chunk's solid ground, or the underside.
							if (Hidden && !G.InBounds(Q[0], Q[1], Q[2]))
							{
								if (D == 2) { if (Side == 0 && Hidden->bBottom) { Mask[N] = 0; continue; } }
								else
								{
									const TArray<int16>& Floor = Hidden->Side[D * 2 + Side];
									const int32 Along = D == 0 ? P[1] : P[0];
									if (Floor.IsValidIndex(Along) && P[2] < Floor[Along]) { Mask[N] = 0; continue; }
								}
							}
							int32 Edges = 0;
							int32 Nb[3] = { P[0], P[1], P[2] };
							Nb[U] = I - 1; if (Open(Nb)) { Edges |= 1; }
							Nb[U] = I + 1; if (Open(Nb)) { Edges |= 2; }
							Nb[U] = I;
							Nb[V] = J - 1; if (Open(Nb)) { Edges |= 4; }
							Nb[V] = J + 1; if (Open(Nb)) { Edges |= 8; }
							Mask[N] = A | (Edges << 8);
						}
					}

					// Greedy merge rectangles.
					N = 0;
					for (int32 J = 0; J < Dims[V]; ++J)
					{
						for (int32 I = 0; I < Dims[U];)
						{
							const int32 Key = Mask[N];
							if (Key == 0) { ++I; ++N; continue; }
							const int32 C = Key & 0xFF;
							const int32 Edges = Key >> 8;

							int32 W = 1;
							while (I + W < Dims[U] && Mask[N + W] == Key) { ++W; }
							int32 H = 1;
							bool bDone = false;
							while (J + H < Dims[V])
							{
								for (int32 K = 0; K < W; ++K)
								{
									if (Mask[N + K + H * Dims[U]] != Key) { bDone = true; break; }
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

							const CMPal::FSurface& Surf = CMPal::Surface((uint8)C);
							const FVector2D Size((float)W, (float)H);
							const FVector2D EdgeGlow((float)Edges, Surf.Glow);
							const FVector2D ShineMetal(Surf.Shine, Surf.Metal);
							const int32 VI = Out.Vertices.Num();
							Out.Vertices.Add(P0); Out.Vertices.Add(P1); Out.Vertices.Add(P2); Out.Vertices.Add(P3);
							for (int32 K = 0; K < 4; ++K)
							{
								Out.Normals.Add(Normal);
								Out.Colors.Add(Pal.IsValidIndex(C) ? Pal[C] : FLinearColor::White);
								Out.UV1.Add(Size);
								Out.UV2.Add(EdgeGlow);
								Out.UV3.Add(ShineMetal);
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

	void CreateSection(UProceduralMeshComponent* Comp, int32 Section, const FCMMeshData& Data, bool bCollision)
	{
		if (!Comp) return;
		TArray<FProcMeshTangent> Tangents;
		const int32 N = Data.Vertices.Num();
		if (Data.UV1.Num() == N && Data.UV2.Num() == N && Data.UV3.Num() == N)
		{
			Comp->CreateMeshSection_LinearColor(Section, Data.Vertices, Data.Triangles, Data.Normals, Data.UVs,
				Data.UV1, Data.UV2, Data.UV3, Data.Colors, Tangents, bCollision);
			return;
		}
		// Hand-built geometry appended after the mesher: pad the voxel-look channels with zeros (the old look).
		TArray<FVector2D> E[3] = { Data.UV1, Data.UV2, Data.UV3 };
		for (TArray<FVector2D>& A : E) { A.SetNumZeroed(N); }
		Comp->CreateMeshSection_LinearColor(Section, Data.Vertices, Data.Triangles, Data.Normals, Data.UVs,
			E[0], E[1], E[2], Data.Colors, Tangents, bCollision);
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
		CreateSection(Comp, Section, Data, bCollision);
		if (Material) { Comp->SetMaterial(Section, Material); }
	}
}
