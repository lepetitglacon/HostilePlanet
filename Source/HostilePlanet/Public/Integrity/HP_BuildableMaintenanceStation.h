#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableFactory.h"
#include "HP_BuildableMaintenanceStation.generated.h"

class UStaticMeshComponent;
class UFGInventoryComponent;
class UFGFactoryConnectionComponent;
class UFGItemDescriptor;
class UHP_RepairAgentComponent;

/**
 * LE POSTE DE MAINTENANCE (#60) : le centre de l'entretien de la base. Il **stocke** (kits et
 * batteries), il **montre** (la liste des abîmés), et il **héberge les agents** qui, eux, réparent.
 *
 * IL NE RÉPARE PLUS LUI-MÊME (2026-08-08). Il l'a fait, et c'était le problème : un bâtiment qui
 * balaye son rayon rend décoratifs le rumba puis les drones prévus après lui. La ronde est donc
 * partie dans `UHP_RepairAgentComponent`, qui explique le raisonnement en détail. Le poste garde la
 * caisse et les compteurs ; l'agent dépense.
 *
 * Conséquence assumée : **un poste sans agent ne répare rien.** C'est ce qui laisse sa place à
 * l'outil de réparation à main (#45) en début de partie.
 *
 * Il ne tient AUCUNE liste non plus : il consomme le registre des abîmés du subsystem d'intégrité
 * (#43) — « on stocke l'exception, pas la norme », et une seule source de vérité pour
 * `/repair list`, la réparation manuelle et les agents.
 *
 * DEUX STOCKS, DEUX TAPIS : les kits (ce qu'on dépense) et les batteries vanilla (ce qui fait
 * tourner les agents). Le patron vient du jeu — `AFGBuildableDroneStation` tient de la même façon
 * un inventaire de marchandise et un inventaire de carburant. Un connecteur ne pousse que dans UN
 * inventaire : d'où deux entrées de tapis sur deux faces, et non un connecteur qui trierait en
 * silence.
 *
 * v1 tout C++ : mesh vanilla (l'atelier d'équipement) posé au constructeur — visible sans aucune
 * coquille BP, comme la source de munitions. La coquille visuelle propre viendra plus tard.
 */
UCLASS()
class HOSTILEPLANET_API AHP_BuildableMaintenanceStation : public AFGBuildableFactory
{
	GENERATED_BODY()

public:
	AHP_BuildableMaintenanceStation();

	/** Le poste le plus proche d'un point, ou nullptr. Sert aux cheats et aux agents orphelins. */
	static AHP_BuildableMaintenanceStation* FindNearest(const UObject* WorldContext, const FVector& Origin);

	/** Kits en stock (lisible par les cheats). */
	int32 GetKitCount() const;

	/** Batteries en stock — l'énergie des agents d'entretien (rumbas, puis drones). */
	int32 GetBatteryCount() const;

	/**
	 * Retire des kits pour une réparation. Renvoie false et ne retire RIEN si le stock ne suffit
	 * pas — une réparation à moitié payée n'existe pas.
	 */
	bool ConsumeKits(int32 Count);

	/** Un agent vient de réparer : le poste tient les compteurs de tout ce qu'il alimente. */
	void NotifyRepairDone(int32 KitsSpent);

	int32 GetRepairedTotal() const { return RepairedTotal; }
	int32 GetKitsSpentTotal() const { return KitsSpentTotal; }

	/**
	 * L'agent de transition, éteint par défaut, que `/repair auto` allume.
	 *
	 * Il existe pour ne pas perdre le banc d'essai de la ronde entre le moment où le poste a cessé
	 * de réparer et celui où le rumba roulera. Ce n'est pas un brouillon : c'est exactement le
	 * composant qui sera monté sur le rumba, simplement porté par le bâtiment en attendant.
	 */
	UHP_RepairAgentComponent* GetStationAgent() const { return StationAgent; }

protected:
	virtual void BeginPlay() override;

private:
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Les kits, déposés par tapis (le connecteur pousse ici). */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGInventoryComponent> KitInventory;

	/** Les batteries, déposées par l'autre tapis. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGInventoryComponent> BatteryInventory;

	/** Entrée de tapis des kits, face -X de l'établi. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGFactoryConnectionComponent> Input0;

	/** Entrée de tapis des batteries, face +X — l'opposée, pour qu'on ne les confonde pas. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UFGFactoryConnectionComponent> Input1;

	/**
	 * La batterie vanilla, résolue AU CONSTRUCTEUR — un FClassFinder appelé ailleurs compile puis
	 * tue le chargement de la partie. On garde la classe pour restreindre les slots en BeginPlay.
	 */
	UPROPERTY()
	TSubclassOf<UFGItemDescriptor> BatteryItemClass;

	/** La ronde de transition (`/repair auto`). Voir GetStationAgent. */
	UPROPERTY(VisibleAnywhere, Category = "HostilePlanet|Maintenance")
	TObjectPtr<UHP_RepairAgentComponent> StationAgent;

	int32 RepairedTotal = 0;
	int32 KitsSpentTotal = 0;
};
