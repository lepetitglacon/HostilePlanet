#pragma once

#include "CoreMinimal.h"
#include "Buildables/FGBuildableFactory.h"
#include "HP_BuildableAmmoSource.generated.h"

class UStaticMeshComponent;
class UFGInventoryComponent;
class UFGItemDescriptor;
class UFGFactoryConnectionComponent;

/**
 * Bâtiment de TEST : une source de munitions infinie (~100/min) sur sa sortie tapis.
 *
 * But : valider la boucle convoyeur -> tourelle -> douilles sans avoir à construire une vraie usine
 * de munitions. On branche un tapis de sa sortie vers l'entrée de la tourelle, et ça tire en continu.
 *
 * Fonctionnement : un timer maintient l'inventaire de sortie rempli jusqu'à un plafond ; le tapis y
 * puise à sa propre vitesse. Le débit est donc borné par notre cadence d'ajout (1 cartouche / 0,6 s =
 * 100/min), pas illimité — « infini » = ne s'épuise jamais.
 *
 * Sert aussi de test du câblage connecteur<->inventaire (SetInventory), le même que la tourelle.
 * Autorité serveur uniquement.
 */
UCLASS()
class HOSTILEPLANET_API AHP_BuildableAmmoSource : public AFGBuildableFactory
{
	GENERATED_BODY()

public:
	AHP_BuildableAmmoSource();

	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/** Silhouette (corps de smelter réutilisé, pour la distinguer de la tourelle). */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|AmmoSource")
	TObjectPtr<UStaticMeshComponent> Mesh;

	/** Bac de sortie : rempli en munitions, vidé par le tapis. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|AmmoSource")
	TObjectPtr<UFGInventoryComponent> OutputInventory;

	/** Connecteur de tapis SORTIE, lié à OutputInventory. */
	UPROPERTY(VisibleAnywhere, BlueprintReadOnly, Category = "HostilePlanet|AmmoSource")
	TObjectPtr<UFGFactoryConnectionComponent> Output0;

	/** Munition produite (cartouche standard). Résolue AU CONSTRUCTEUR (ConstructorHelpers interdits ailleurs). */
	UPROPERTY()
	TSubclassOf<UFGItemDescriptor> AmmoItemClass;

private:
	/** Ajoute 1 munition si le stock est sous le plafond -> débit borné à ~100/min. */
	void FillTick();

	/** Plafond de stock : au-delà, on n'ajoute plus (sert de tampon pour le tapis). */
	static constexpr int32 StockCap = 50;

	FTimerHandle FillTimerHandle;
};
