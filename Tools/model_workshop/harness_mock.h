// Minimal stand-ins for the Unreal types used by enemy BuildBody() code, so the real C++ can run
// outside the engine and report the voxel parts it builds. Used by import_models.py only.
#pragma once
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <string>
#include <vector>
#include <algorithm>
#include <cstdarg>
typedef uint8_t uint8; typedef int32_t int32; typedef uint32_t uint32;
#define TEXT(x) x
#define FORCEINLINE inline
#define PI 3.14159265358979f
struct FVector {
	double X = 0, Y = 0, Z = 0;
	FVector() {}
	explicit FVector(double V) : X(V), Y(V), Z(V) {}
	FVector(double A, double B, double C) : X(A), Y(B), Z(C) {}
	static const FVector ZeroVector, ForwardVector, OneVector;
	FVector operator+(const FVector& O) const { return FVector(X + O.X, Y + O.Y, Z + O.Z); }
	FVector operator-(const FVector& O) const { return FVector(X - O.X, Y - O.Y, Z - O.Z); }
	FVector operator*(double S) const { return FVector(X * S, Y * S, Z * S); }
	FVector operator-() const { return FVector(-X, -Y, -Z); }
};
inline const FVector FVector::ZeroVector(0, 0, 0);
inline const FVector FVector::ForwardVector(1, 0, 0);
inline const FVector FVector::OneVector(1, 1, 1);
struct FMath {
	template <class T> static T Min(T A, T B) { return A < B ? A : B; }
	template <class T> static T Max(T A, T B) { return A > B ? A : B; }
	template <class T> static T Abs(T A) { return A < 0 ? -A : A; }
	template <class T> static T Square(T A) { return A * A; }
	template <class T> static T Clamp(T V, T A, T B) { return V < A ? A : (V > B ? B : V); }
	static float Sqrt(float V) { return std::sqrt(V); }
	static float Sin(float V) { return std::sin(V); }
	static float Cos(float V) { return std::cos(V); }
	static float Atan2(float A, float B) { return std::atan2(A, B); }
	static float Lerp(float A, float B, float T) { return A + (B - A) * T; }
	static int32 FloorToInt(float V) { return (int32)std::floor(V); }
	static int32 CeilToInt(float V) { return (int32)std::ceil(V); }
	static int32 RoundToInt(float V) { return (int32)std::lround(V); }
	static int32 TruncToInt(float V) { return (int32)V; }
};
struct FString {
	std::string S;
	static FString Printf(const char* Fmt, ...) {
		char B[256]; va_list A; va_start(A, Fmt); vsnprintf(B, sizeof B, Fmt, A); va_end(A);
		FString R; R.S = B; return R;
	}
	const char* operator*() const { return S.c_str(); }
};
template <class T> struct TArray : std::vector<T> {
	using std::vector<T>::vector;
	int32 Add(const T& V) { this->push_back(V); return (int32)this->size() - 1; }
	int32 Num() const { return (int32)this->size(); }
	void SetNumZeroed(int32 N) { this->assign(N, T()); }
	void Reset() { this->clear(); }
};
template <class T> using TObjectPtr = T*;
inline uint32 CMHash(int32 X, int32 Y, int32 Z = 0, uint32 Seed = 0)
{
	uint32 H = (uint32)X * 374761393u + (uint32)Y * 668265263u + (uint32)Z * 2246822519u + Seed * 3266489917u;
	H = (H ^ (H >> 13)) * 1274126177u;
	return H ^ (H >> 16);
}
inline float CMHash01(int32 X, int32 Y, int32 Z = 0, uint32 Seed = 0) { return (CMHash(X, Y, Z, Seed) & 0xFFFF) / 65535.f; }
struct FCMVoxelGrid {
	int32 SX = 0, SY = 0, SZ = 0; std::vector<uint8> Data;
	FCMVoxelGrid() {}
	FCMVoxelGrid(int32 X, int32 Y, int32 Z) { Init(X, Y, Z); }
	void Init(int32 X, int32 Y, int32 Z) { SX = X; SY = Y; SZ = Z; Data.assign(X * Y * Z, 0); }
	bool InBounds(int32 X, int32 Y, int32 Z) const { return X >= 0 && Y >= 0 && Z >= 0 && X < SX && Y < SY && Z < SZ; }
	uint8 Get(int32 X, int32 Y, int32 Z) const { return InBounds(X, Y, Z) ? Data[(Z * SY + Y) * SX + X] : 0; }
	void Set(int32 X, int32 Y, int32 Z, uint8 V) { if (InBounds(X, Y, Z)) Data[(Z * SY + Y) * SX + X] = V; }
	void Box(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V) {
		for (int32 Z = std::min(Z0, Z1); Z <= std::max(Z0, Z1); ++Z) for (int32 Y = std::min(Y0, Y1); Y <= std::max(Y0, Y1); ++Y)
			for (int32 X = std::min(X0, X1); X <= std::max(X0, X1); ++X) Set(X, Y, Z, V);
	}
	void BoxIfEmpty(int32 X0, int32 Y0, int32 Z0, int32 X1, int32 Y1, int32 Z1, uint8 V) {
		for (int32 Z = std::min(Z0, Z1); Z <= std::max(Z0, Z1); ++Z) for (int32 Y = std::min(Y0, Y1); Y <= std::max(Y0, Y1); ++Y)
			for (int32 X = std::min(X0, X1); X <= std::max(X0, X1); ++X) if (!Get(X, Y, Z)) Set(X, Y, Z, V);
	}
	void Ellipsoid(float CX, float CY, float CZ, float RX, float RY, float RZ, uint8 V) {
		for (int32 Z = FMath::FloorToInt(CZ - RZ); Z <= FMath::CeilToInt(CZ + RZ); ++Z)
			for (int32 Y = FMath::FloorToInt(CY - RY); Y <= FMath::CeilToInt(CY + RY); ++Y)
				for (int32 X = FMath::FloorToInt(CX - RX); X <= FMath::CeilToInt(CX + RX); ++X) {
					const float DX = (X + 0.5f - CX) / RX, DY = (Y + 0.5f - CY) / RY, DZ = (Z + 0.5f - CZ) / RZ;
					if (DX * DX + DY * DY + DZ * DZ <= 1.f) Set(X, Y, Z, V);
				}
	}
};
struct UMaterialInterface {}; struct UMaterialInstanceDynamic { static UMaterialInstanceDynamic* Create(void*, void*) { return nullptr; } void SetVectorParameterValue(...) {} };
template <class T> T* LoadObject(void*, const char*) { return nullptr; }
struct USceneComponent {};
struct UProceduralMeshComponent : USceneComponent {
	std::string Name; FCMVoxelGrid Grid; FVector Pivot, Offset, Scale = FVector(1); UProceduralMeshComponent* Parent = nullptr; bool Visible = true;
	void SetVisibility(bool B) { Visible = B; }
	void SetRelativeScale3D(const FVector& S) { Scale = S; }
	void SetCastShadow(bool) {} void SetMaterial(int, void*) {} void DestroyComponent() {}
};
template <class T> struct TActorIterator { TActorIterator(void*) {} explicit operator bool() const { return false; } void operator++() {} T* operator*() { return nullptr; } };
struct ACMArea; struct ACMArenaRock;
struct MockEnemy {
	float BodyVoxelSize = 7.5f;
	std::vector<UProceduralMeshComponent*> Parts;
	void* GetWorld() { return nullptr; }
	UProceduralMeshComponent* AddPart(const char* Name, const FCMVoxelGrid& G, const FVector& Pivot, USceneComponent* Parent, const FVector& Off) {
		auto* P = new UProceduralMeshComponent(); P->Name = Name; P->Grid = G; P->Pivot = Pivot; P->Offset = Off;
		P->Parent = static_cast<UProceduralMeshComponent*>(Parent); Parts.push_back(P); return P;
	}
	void Dump(const char* Cls) {
		printf("{\"class\":\"%s\",\"voxelSize\":%g,\"parts\":[", Cls, BodyVoxelSize);
		for (size_t I = 0; I < Parts.size(); ++I) {
			auto* P = Parts[I];
			printf("%s{\"name\":\"%s\",\"parent\":%s%s%s,\"size\":[%d,%d,%d],\"pivot\":[%g,%g,%g],\"offset\":[%g,%g,%g],\"scale\":[%g,%g,%g],\"hidden\":%s,\"data\":[",
				I ? "," : "", P->Name.c_str(), P->Parent ? "\"" : "", P->Parent ? P->Parent->Name.c_str() : "null", P->Parent ? "\"" : "",
				P->Grid.SX, P->Grid.SY, P->Grid.SZ, P->Pivot.X, P->Pivot.Y, P->Pivot.Z, P->Offset.X, P->Offset.Y, P->Offset.Z,
				P->Scale.X, P->Scale.Y, P->Scale.Z, P->Visible ? "false" : "true");
			for (size_t K = 0; K < P->Grid.Data.size(); ++K) printf("%s%d", K ? "," : "", P->Grid.Data[K]);
			printf("]}");
		}
		printf("]}\n");
	}
};
