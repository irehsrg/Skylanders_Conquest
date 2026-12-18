// Skylanders Conquest - Team colours and the team rim glow

#include "SkylandersTeamColors.h"
#include "Components/MeshComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialInterface.h"
#include "UObject/ObjectKey.h"

namespace SkylandersTeam
{
	FLinearColor Color(ETowerTeam Team)
	{
		return Team == ETowerTeam::Friendly
			? FLinearColor(0.10f, 0.42f, 1.0f)
			: FLinearColor(1.0f, 0.10f, 0.08f);
	}

	FLinearColor BarColor(ETowerTeam Team)
	{
		return Team == ETowerTeam::Friendly
			? FLinearColor(0.20f, 0.58f, 1.0f)
			: FLinearColor(0.95f, 0.14f, 0.12f);
	}

	FLinearColor TextColor(ETowerTeam Team)
	{
		return Team == ETowerTeam::Friendly
			? FLinearColor(0.60f, 0.82f, 1.0f)
			: FLinearColor(1.0f, 0.55f, 0.50f);
	}

	// Weak on both sides: meshes die with their actors and the entry just goes stale.
	static TMap<FObjectKey, TWeakObjectPtr<UMaterialInstanceDynamic>>& Rims()
	{
		static TMap<FObjectKey, TWeakObjectPtr<UMaterialInstanceDynamic>> Map;
		return Map;
	}

	void ApplyRim(UMeshComponent* Mesh, ETowerTeam Team)
	{
		if (!Mesh) return;
		// Built by Scripts/CreateTeamRimMaterial.py. Without it there is simply no
		// rim; rings and bars still carry the team colour.
		UMaterialInterface* Base = LoadObject<UMaterialInterface>(nullptr, TEXT("/Game/VFX/M_TeamRim.M_TeamRim"), nullptr, LOAD_NoWarn | LOAD_Quiet);
		if (!Base) return;

		UMaterialInstanceDynamic* Mid = UMaterialInstanceDynamic::Create(Base, Mesh);
		if (!Mid) return;
		// Additive, so push a little past 1 to survive bright textures and daylight.
		// Much higher and small models (minions) turn into solid colour blobs.
		Mid->SetVectorParameterValue(FName("Color"), Color(Team) * 1.15f);
		Mesh->SetOverlayMaterial(Mid);

		if (Rims().Num() > 256)
		{
			for (auto It = Rims().CreateIterator(); It; ++It)
			{
				if (!It.Value().IsValid()) It.RemoveCurrent();
			}
		}
		Rims().Add(FObjectKey(Mesh), Mid);
	}

	void RestoreRim(UMeshComponent* Mesh)
	{
		if (!Mesh) return;
		UMaterialInstanceDynamic* Mid = nullptr;
		if (const TWeakObjectPtr<UMaterialInstanceDynamic>* Found = Rims().Find(FObjectKey(Mesh)))
		{
			Mid = Found->Get();
		}
		Mesh->SetOverlayMaterial(Mid);
	}
}
