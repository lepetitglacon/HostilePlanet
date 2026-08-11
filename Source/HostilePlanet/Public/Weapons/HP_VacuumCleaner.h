#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipment.h"
#include "HP_VacuumCleaner.generated.h"

class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;

/**
 * LE VACUUM CLEANER (#87) : la fin de la corvée du loot.
 *
 * Après une vague, trente cadavres devant le périmètre et le jeu demande de cliquer sur chacun.
 * Cet outil la supprime : on MAINTIENT le clic, tout le loot tombé au sol dans le rayon est
 * aspiré vers l'inventaire. Palier mécanique — les roombas (#97) en seront la version autonome,
 * un palier plus tard, bornée à la zone du poste de maintenance ; lui reste l'outil DE TERRAIN.
 *
 * CE QU'IL ASPIRE : les `AFGItemPickup_Spawnable` — la classe des items TOMBÉS au sol (loot de
 * cadavres via FGAttachedLootComponent, drops divers). PAS `AFGItemPickup` tout court : c'est la
 * classe des ressources PLACÉES dans le monde (baies, limaces, minerai au sol), et les aspirer à
 * 8 m tuerait l'exploration. La flore n'est pas touchée non plus : la tronçonneuse existe.
 *
 * INVENTAIRE PLEIN : `AddStack(..., allowPartialAdd)` ne prend que ce qui rentre, le reste RESTE
 * AU SOL dans son pickup — rien n'est détruit en silence (exigence de la card #87).
 *
 * OÙ VIT LA DÉCISION : l'aspiration tourne sur le SERVEUR (timer à 4 Hz), comme la réparation de
 * l'outil (#45) — un client ne décide ni du contenu d'un inventaire ni de la mort d'un pickup.
 */
UCLASS()
class HOSTILEPLANET_API AHP_VacuumCleaner : public AFGEquipment
{
	GENERATED_BODY()

public:
	AHP_VacuumCleaner();

	virtual void BeginPlay() override;
	virtual void UnEquip() override;

	/** Rayon d'aspiration (cm) autour du joueur. Réglable en jeu : /vacuum radius. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float SuctionRadius = 800.f;

	/** Période (s) entre deux impulsions de collecte pendant que le clic est maintenu. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float CollectPeriod = 0.25f;

	/** Pickups traités par impulsion — étale le coût, et l'effet « aspiré un par un » se voit. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	int32 MaxPickupsPerPulse = 5;

	/** Recale le mesh dans la main, en jeu (/vacuum grip). Même pattern que le katana. */
	void SetGripOffset(const FVector& NewOffset);
	void SetGripRotation(const FRotator& NewRotation);
	FVector GetGripOffset() const { return GripOffset; }
	FRotator GetGripRotation() const { return GripRotation; }
	void SetSuctionRadius(float NewRadius) { SuctionRadius = NewRadius; }

protected:
	virtual void HandleDefaultEquipmentActionEvent(EDefaultEquipmentAction Action, EDefaultEquipmentActionEvent ActionEvent) override;

private:
	/** Démarre/arrête l'aspiration, côté serveur — le geste vient du client qui tient l'outil. */
	UFUNCTION(Server, Reliable)
	void Server_SetSuction(bool bActive);

	/** Une impulsion de collecte : ramasse jusqu'à MaxPickupsPerPulse pickups dans le rayon. */
	void CollectPulse();

	/** Le point d'accroche sur hand_rSocket ; le mesh vient dessous. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Vacuum")
	TObjectPtr<USceneComponent> ToolRoot;

	/** La carcasse visible — SKELETAL, comme tout équipement en main (un static est invisible). */
	UPROPERTY(VisibleDefaultsOnly, Category = "HostilePlanet|Vacuum")
	TObjectPtr<USkeletalMeshComponent> VacuumMeshComponent;

	/** Le mesh Blender (docs/fbx/vacuum_hp.blend) : buse vers +X, origine à la poignée.
	 *  Chargé au BeginPlay — même pattern que le fusil et le katana. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	TSoftObjectPtr<USkeletalMesh> VacuumMeshAsset;

	/** Calage du mesh dans la main : la pose Generic1Hand est faite pour le scanner vanilla,
	 *  pas pour notre géométrie. Réglé en jeu (/vacuum grip) puis figé ici. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	FVector GripOffset = FVector::ZeroVector;

	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	FRotator GripRotation = FRotator::ZeroRotator;

	/** Timer serveur de l'aspiration ; actif seulement clic maintenu. */
	FTimerHandle SuctionTimerHandle;

	/** Anti-spam du log « inventaire plein » : une ligne par maintien, pas une par impulsion. */
	bool bLoggedFullThisHold = false;
};
