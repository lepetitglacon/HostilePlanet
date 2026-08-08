#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "Components/SkeletalMeshComponent.h" // EVisibilityBasedAnimTickOption
#include "HP_MobComponent.generated.h"

/**
 * Le lien acteur → record (#73). Posé EN CODE sur chaque créature instanciée par le director,
 * il permet de retrouver le `FHP_MobRecord` au moment de la mort, de la ré-absorption, ou d'une
 * destruction qu'on n'a pas décidée (timer d'orphelin du jeu).
 *
 * Rien d'autre : l'état vit dans le record, les décisions dans le director. Ce composant est une
 * étiquette, pas un cerveau.
 */
UCLASS()
class HOSTILEPLANET_API UHP_MobComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY()
	uint64 MobId = 0;

	UPROPERTY()
	FName GroupKey;

	/**
	 * Réglage d'animation du mesh AVANT que la forme `Visual` ne l'écrase — pour le rendre tel
	 * quel à la promotion en `Instantiated`. Restaurer une valeur codée en dur changerait le
	 * comportement vanilla de la créature sans que rien ne le dise.
	 */
	UPROPERTY()
	EVisibilityBasedAnimTickOption OriginalAnimTickOption = EVisibilityBasedAnimTickOption::AlwaysTickPoseAndRefreshBones;
};
