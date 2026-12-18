// Skylanders Conquest - One place for "which side is this?"
//
// Both teams field the same minion models and several of the same gods, so
// colour is the only thing that tells them apart. Every team cue (health bars,
// ground rings, the rim glow on the model itself) reads its colour from here so
// they always agree: the player's side is blue, the other side is red.

#pragma once

#include "CoreMinimal.h"
#include "SkylandersTower.h" // ETowerTeam

class AActor;
class UMeshComponent;

namespace SkylandersTeam
{
	/** Saturated team colour for rings and world-space markers. */
	SKYLANDERS_CONQUEST_API FLinearColor Color(ETowerTeam Team);

	/** Slightly brighter variant that stays readable as a thin health bar. */
	SKYLANDERS_CONQUEST_API FLinearColor BarColor(ETowerTeam Team);

	/** Pale variant for name text over a unit's head. */
	SKYLANDERS_CONQUEST_API FLinearColor TextColor(ETowerTeam Team);

	/**
	 * Gives the mesh a team-coloured rim glow (an overlay material, so the model's
	 * own textures are untouched). Remembered per mesh so RestoreRim can put it
	 * back after something else borrows the overlay slot.
	 */
	SKYLANDERS_CONQUEST_API void ApplyRim(UMeshComponent* Mesh, ETowerTeam Team);

	/** Sets the mesh's overlay back to its team rim, or clears it if it has none. */
	SKYLANDERS_CONQUEST_API void RestoreRim(UMeshComponent* Mesh);
}
