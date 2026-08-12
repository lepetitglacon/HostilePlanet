#pragma once

#include "CoreMinimal.h"
#include "Equipment/FGEquipment.h"
#include "HP_VacuumCleaner.generated.h"

class AFGItemPickup;
class USceneComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UStaticMeshComponent;

/**
 * LE VACUUM CLEANER (#87) : la fin de la corvée du loot.
 *
 * Après une vague, trente cadavres devant le périmètre et le jeu demande de cliquer sur chacun.
 * Cet outil la supprime : on MAINTIENT le clic, le loot tombé au sol dans le rayon est ATTIRÉ
 * vers le joueur (il vole, on le voit venir), puis encaissé à l'arrivée. Palier mécanique — les
 * roombas (#97) en seront la version autonome un palier plus tard ; lui reste l'outil DE TERRAIN.
 *
 * CE QU'IL ASPIRE : les `AFGItemPickup` nés EN COURS DE JEU — drops de mort des créatures, objets
 * lâchés. Le discriminant est `RF_WasLoaded`, le même que `/fauna loot clean` : seul un acteur
 * chargé depuis le paquet de la carte le porte, donc les baies, limaces et minerais PLACÉS dans le
 * monde sont épargnés — aspirer l'exploration à 8 m tuerait le jeu. La flore n'est pas touchée non
 * plus : la tronçonneuse existe.
 *
 * INVENTAIRE PLEIN : `AddStack(..., allowPartialAdd)` ne prend que ce qui rentre ; le surplus est
 * REPOSÉ au sol, collision rendue — rien n'est détruit en silence (exigence de la card #87).
 *
 * LE VOL SE VOIT — ET LE PICKUP NE BOUGE PAS. Déplacer l'acteur du jeu ne marche pas (racine
 * Static, attaches variables) : le pickup est donc CACHÉ sur place, et c'est un mesh à NOUS
 * (le mesh monde de l'item, `UFGItemDescriptor::GetItemMesh`, porté par l'outil en coordonnées
 * absolues) qui vole vers le joueur en tournant. L'encaissement réel attend l'arrivée du visuel ;
 * inventaire plein = le pickup est simplement ré-affiché là où il a toujours été.
 *
 * (La suppression des hitbox du loot, elle, est un besoin séparé : voir AHP_LootGhostSubsystem,
 * toujours actif, vacuum équipé ou pas.)
 *
 * OÙ VIT LA DÉCISION : attraction et encaissement tournent sur le SERVEUR — un client ne décide
 * ni du contenu d'un inventaire ni de la mort d'un pickup. Le cône de vent, lui, est cosmétique :
 * un booléen répliqué l'allume partout.
 */
UCLASS()
class HOSTILEPLANET_API AHP_VacuumCleaner : public AFGEquipment
{
	GENERATED_BODY()

public:
	AHP_VacuumCleaner();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void Tick(float DeltaSeconds) override;
	virtual void UnEquip() override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;

	/** Rayon d'aspiration (cm) autour du joueur. Réglable en jeu : /vacuum radius. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float SuctionRadius = 800.f;

	/** Période (s) entre deux balayages de recrutement pendant que le clic est maintenu. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float CollectPeriod = 0.25f;

	/** Loots en vol simultanés au maximum — l'effet « aspiré un par un » se voit, et le tick reste borné. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	int32 MaxAttracted = 8;

	/** Vitesse de vol du loot vers le joueur (cm/s). Il accélère en approchant. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float AttractSpeed = 1400.f;

	/** Distance (cm) au joueur en dessous de laquelle le loot en vol est encaissé. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	float CollectDistance = 120.f;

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

	/** Un balayage de recrutement : met en vol jusqu'à MaxAttracted loots du rayon. */
	void CollectPulse();

	/** Met un pickup en vol : détache du cadavre, coupe physique et collision. */
	void StartAttracting(AFGItemPickup* Pickup);

	/** L'arrivée : encaisse ce qui rentre, repose le surplus au sol. */
	void FinishAttracting(AFGItemPickup* Pickup);

	/** Retire le mesh de vol greffé sur un pickup (arrivée, surplus reposé, ou rangement). */
	void RemoveFlightVisual(AFGItemPickup* Pickup);

	/** Le cône de vent s'allume/s'éteint partout via ce booléen répliqué. */
	UFUNCTION()
	void OnRep_SuctionFx();

	/** Le point d'accroche sur hand_rSocket ; le mesh vient dessous. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Vacuum")
	TObjectPtr<USceneComponent> ToolRoot;

	/** La carcasse visible — SKELETAL, comme tout équipement en main (un static est invisible). */
	UPROPERTY(VisibleDefaultsOnly, Category = "HostilePlanet|Vacuum")
	TObjectPtr<USkeletalMeshComponent> VacuumMeshComponent;

	/** Le cône de vent translucide au bout de la buse (os NozzleSocket), visible en aspirant.
	 *  Placeholder : verre vanilla — un vrai matériau à panneur de vent demandera un asset
	 *  éditeur (recette à part). */
	UPROPERTY(VisibleDefaultsOnly, Category = "HostilePlanet|Vacuum")
	TObjectPtr<UStaticMeshComponent> WindConeComponent;

	/** Le mesh Blender (docs/fbx/vacuum_hp.blend) : buse vers +X, origine à la poignée.
	 *  Chargé au BeginPlay — même pattern que le fusil et le katana. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	TSoftObjectPtr<USkeletalMesh> VacuumMeshAsset;

	/** Calibré en jeu au /vacuum grip le 2026-08-12. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	FVector GripOffset = FVector(0.f, 0.f, -10.f);

	/** Calibré en jeu au /vacuum grip le 2026-08-12. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Vacuum")
	FRotator GripRotation = FRotator(20.f, -20.f, 0.f);

	/** État cosmétique de l'aspiration, répliqué pour le cône de vent des autres joueurs. */
	UPROPERTY(ReplicatedUsing = OnRep_SuctionFx)
	bool bSuctionFx = false;

	/** Les loots actuellement en vol vers le joueur (serveur uniquement). */
	UPROPERTY()
	TArray<TObjectPtr<AFGItemPickup>> AttractedPickups;

	/** Le mesh d'item greffé à chaque pickup en vol — ce que le joueur voit voler. */
	UPROPERTY()
	TMap<TObjectPtr<AFGItemPickup>, TObjectPtr<UStaticMeshComponent>> FlightVisuals;

	/** Timer serveur du recrutement (maintien du clic). */
	FTimerHandle SuctionTimerHandle;

	/** true tant que le clic est maintenu, côté serveur — le recrutement s'arrête au relâché,
	 *  les loots déjà en vol finissent leur course. */
	bool bSuctionHeld = false;

	/** Anti-spam du log « inventaire plein » : une ligne par maintien, pas une par impulsion. */
	bool bLoggedFullThisHold = false;
};
