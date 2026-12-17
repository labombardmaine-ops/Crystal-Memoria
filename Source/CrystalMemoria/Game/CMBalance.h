#pragma once

#include "CoreMinimal.h"

class ACMEnemy;

/**
 * Enemy and attack numbers from Content/Data/EnemyBalance.csv (written by the Balance Editor).
 * One row per enemy (Enemy = the class name without "ACM", e.g. Slime, Tuskboar, CrystalSnapper),
 * one column per number. A blank cell, a missing column or a missing file keeps the value in code.
 * The file is read again whenever it changes (checked when an enemy spawns), so tuning needs no rebuild:
 * save the CSV, then leave and re-enter the area (or respawn) to see the new numbers.
 */
struct CRYSTALMEMORIA_API FCMBalance
{
	/** A number for an enemy's row, or Default when the CSV has none. */
	static float Get(const FString& Enemy, const TCHAR* Column, float Default);
	/** Sets an enemy's base stats (health, contact damage, speeds, radii, rewards, drop chances) from its row. */
	static void ApplyEnemy(ACMEnemy* Enemy);
	/** The row name for an enemy: its class name without the CM prefix. */
	static FString RowOf(const UObject* Enemy);
	/** Reads the CSV again if it changed on disk. */
	static void RefreshIfChanged();
	static FString Path();
};
