#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableFactory.h"
#include "HP_BuildableMaintenanceStation.generated.h"

class UStaticMeshComponent;
class UFGInventoryComponent;
class UFGFactoryConnectionComponent;

/**
 * LE POSTE DE MAINTENANCE (#60) : alimenté en kits par convoyeur, il répare TOUT SEUL les
 * bâtiments abîmés dans son rayon. C'est ce qui ferme la boucle de la v0.3 — le joueur n'est plus
 * obligé de revenir à pied après chaque harcèlement.
 *
 * Il ne tient AUCUNE liste : il consomme le registre des abîmés du subsystem d'intégrité (#43) —
 * « on stocke l'exception, pas la norme », et une seule source de vérité pour `/repair list`, la
 * réparation manuelle et l'automatique.
 *
 * Toujours le plus abîmé d'abord : c'est le tri qui minimise la production perdue (une machine à
 * 10 % produit à 10 %). Une réparation = remise à 100 %, payée en kits au prix du subsystem
 * (`GetRepairCostInKits`, proportionnel au manque) — le MÊME prix que `/repair`, sinon les deux
 * chemins divergeraient.
 *
 * v1 tout C++ : mesh vanilla (conteneur Mk1) posé au constructeur — visible sans aucune coquille
 * BP, comme la source de munitions. La coquille visuelle propre viendra plus tard.
 */
UCLASS()
class HOSTILEPLANET_API AHP_BuildableMaintenanceStation : public AFGBuildableFactory
{
	GENERATED_BODY()

public:
	AHP_BuildableMaintenanceStation();

	/** Rayon (cm) de couverture. 300 m : la base principale, pas la carte. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Maintenance")
	float RepairRadius = 30000.f;

	/** Période (s) du passage de réparation. Une machine toutes les 5 s, pas un robinet magique. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Maintenance")
	float RepairInterval = 5.f;

	/** Kits en stock (lisible par les cheats). */
	int32 GetKitCount() const;

	int32 GetRepairedTotal() const { return RepairedTotal; }
	int32 GetKitsSpentTotal() const { return KitsSpentTotal; }

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Un passage : le bâtiment le plus abîmé du rayon, remis à neuf si les kits suffisent. */
	void RepairTick();

	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Les kits, déposés par tapis (le connecteur pousse ici). */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGInventoryComponent> KitInventory;

	/** Entrée de tapis, face -X du conteneur. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGFactoryConnectionComponent> Input0;

	int32 RepairedTotal = 0;
	int32 KitsSpentTotal = 0;

	/** Dernière cible en pénurie déjà signalée — le log ne répète pas la même plainte toutes les 5 s. */
	TWeakObjectPtr<AActor> LastShortageTarget;

	FTimerHandle RepairTimerHandle;
};
