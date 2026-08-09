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

	/** Lance la MONTÉE en visée : sauvegarde la pose RELATIVE d'origine du mesh
	 *  (celle de l'animation) et vise l'alpha 1. Le tick fait le reste. */
	void StartAlign();

	/** Lance la DESCENTE. Le tick continue jusqu'à l'alpha 0 : c'est lui qui
	 *  restaure la pose d'origine et se coupe, sinon l'arme reviendrait d'un coup. */
	void StopAlign();

	/** Allume/éteint le tick du composant avec l'équipement de l'arme. Le tick
	 *  porte la transition de visée ET le recul — ce dernier devant fonctionner
	 *  en tir de hanche, il ne peut pas être lié à la seule visée. */
	void SetEquipped(bool bEquipped);

	float GetEyeDistance() const { return EyeDistance; }

	/** Distance œil-oculaire, bornée : sous ~12 cm le near clip d'UE (~10 cm)
	 *  tranche le tube, et les parois vanilla sont single-face vers l'extérieur
	 *  (on regarde À TRAVERS le tube, jamais DEDANS). */
	void SetEyeDistance(float NewDistance);

	/** Durées de la transition (s). L'épaulé est plus lent que le retour : c'est
	 *  ce que font les FPS modernes — on prend son temps pour viser, on relâche
	 *  vite. Réglables en jeu (/hp rifle scope in|out N). */
	float GetBlendInTime() const { return BlendInTime; }
	float GetBlendOutTime() const { return BlendOutTime; }
	void SetBlendInTime(float NewTime);
	void SetBlendOutTime(float NewTime);

	/** Avancement de la transition, 0 = mains, 1 = œil dans la lunette.
	 *  C'est lui qui pilote AUSSI le FOV (voir AHP_PrecisionRifle). */
	float GetBlendAlpha() const { return mAlpha; }

protected:
	/**
	 * Distance (cm) entre la caméra et l'oculaire (ouverture arrière du tube).
	 *
	 * C'est CE réglage qui décide si la lunette paraît « loin » : plus l'œil est
	 * reculé, plus le tube est petit à l'écran. Le plancher est le near clip d'UE
	 * (~10 cm) : sous ~12 cm le tube se fait trancher. 20 cm était trop reculé.
	 */
	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float EyeDistance = 14.0f;

	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float BlendInTime = 0.30f;

	UPROPERTY(EditDefaultsOnly, Category = "Scope")
	float BlendOutTime = 0.14f;

private:
	/** Pose relative du mesh de l'arme avant la visée, restaurée à la sortie. */
	FTransform mSavedRelativeTransform;

	/** Pose de HANCHE en monde : la pose relative sauvegardée, replacée dans le
	 *  repère du socket de la main. On ne peut PAS la relire sur le composant :
	 *  dès la première frame de visée on a écrit sa transform, donc elle ne
	 *  contient plus la pose de l'animation. */
	FTransform ComputeHipWorldTransform(const class USkeletalMeshComponent* RifleMesh) const;

	/** 0 = mains, 1 = visée. Avance vers mTargetAlpha à la vitesse de la durée
	 *  correspondante (montée ou descente). */
	float mAlpha = 0.0f;
	float mTargetAlpha = 0.0f;

	bool bAligning = false;
};
