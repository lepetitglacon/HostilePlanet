#pragma once

#include "CoreMinimal.h"
#include "Components/SceneComponent.h"
#include "HP_ScopeAlignComponent.generated.h"

/**
 * Alignement œil-lunette du fusil de précision, pendant la visée.
 *
 * Chaque frame de visée, le composant pose la transform MONDE du mesh de l'arme
 * pour que le point de visée (AimPointComponent, au centre de l'oculaire, X+ le
 * long de l'axe optique) soit exactement à EyeDistance DEVANT la caméra, dans
 * ses axes. L'œil est alors mathématiquement sur l'axe du tube : réticule au
 * centre de l'écran, par construction.
 *
 * POURQUOI UN COMPOSANT DÉDIÉ — le CDO d'AFGEquipment met l'acteur en
 * TG_PrePhysics avec tick coupé ; toucher au tick de l'acteur risquerait de
 * dérégler la logique d'AFGWeapon. Ce composant tick en TG_PostUpdateWork,
 * APRÈS l'animation des bras : sinon l'anim réécraserait la pose posée ici.
 * Tick désactivé par défaut, activé uniquement pendant la visée.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ScopeAlignComponent : public USceneComponent
{
	GENERATED_BODY()

public:
	UHP_ScopeAlignComponent();

	// Begin UActorComponent interface
	virtual void TickComponent(float DeltaTime, ELevelTick TickType,
		FActorComponentTickFunction* ThisTickFunction) override;
	// End UActorComponent interface

	/** Entre en alignement : sauvegarde la pose RELATIVE d'origine du mesh de
	 *  l'arme (celle de l'animation) et active le tick. */
	void StartAlign();

	/** Sort de l'alignement : coupe le tick et restaure la pose d'origine,
	 *  l'animation des bras reprend la main. */
	void StopAlign();

	float GetEyeDistance() const { return EyeDistance; }

	/** Distance œil-oculaire, bornée : sous ~12 cm le near clip d'UE (~10 cm)
	 *  tranche le tube, et les parois vanilla sont single-face vers l'extérieur
	 *  (on regarde À TRAVERS le tube, jamais DEDANS). */
	void SetEyeDistance(float NewDistance);

protected:
	/** Distance (cm) entre la caméra et l'oculaire (ouverture arrière du tube). */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float EyeDistance = 20.0f;

private:
	/** Pose relative du mesh de l'arme avant la visée, restaurée à la sortie. */
	FTransform mSavedRelativeTransform;

	bool bAligning = false;
};
