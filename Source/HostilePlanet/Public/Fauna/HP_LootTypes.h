#pragma once

#include "CoreMinimal.h"
#include "Templates/SubclassOf.h"
#include "HP_LootTypes.generated.h"

class UFGItemDescriptor;

/** Une ligne de butin : un item, une fourchette de quantité, une probabilité. */
USTRUCT(BlueprintType)
struct FHP_LootDrop
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Loot")
	TSubclassOf<UFGItemDescriptor> ItemClass;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Loot")
	int32 MinCount = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Loot")
	int32 MaxCount = 1;

	/** 0..1 — tirée indépendamment par ligne : un boss peut cumuler plusieurs drops. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Loot")
	float Chance = 1.f;
};

/**
 * La table de butin d'une espèce (ou d'un boss) : des lignes indépendantes.
 * Tout en C++ (décision 2026-08-12) — overridable plus tard par la config du mod.
 */
USTRUCT(BlueprintType)
struct FHP_LootTable
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Loot")
	TArray<FHP_LootDrop> Drops;

	bool IsEmpty() const { return Drops.Num() == 0; }
};
