#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_SiegeSubsystem.generated.h"

class AFGCreature;

/**
 * Chef d'orchestre du siège (boucle de siège, vagues).
 *
 * Détient un timer : toutes les SpawnInterval secondes, il fait apparaître CountPerWave
 * créatures autour de l'origine du siège, et colle à chacune un UHP_SiegeComponent réglé pour
 * FONCER sur le bâtiment le plus proche (puis attaquer ce qu'elle croise).
 *
 * Piloté par le cheat /siege (start/stop). AModSubsystem : acteur singleton retrouvé par nom via
 * USubsystemActorManager, enregistré dans UHP_GameWorldModule::ModSubsystems. Autorité uniquement
 * (le spawn et l'IA ne tournent que côté serveur/solo).
 */
UCLASS()
class HOSTILEPLANET_API AHP_SiegeSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	AHP_SiegeSubsystem();

	/** Raccourci d'accès depuis n'importe quel UObject ayant un contexte de monde. */
	static AHP_SiegeSubsystem* Get(const UObject* WorldContext);

	/**
	 * Démarre (ou redémarre) les vagues autour d'Origin.
	 * @param InCountPerWave  Nombre de créatures spawnées à chaque vague.
	 */
	void StartSiege(const FVector& Origin, int32 InCountPerWave);

	/** Arrête les vagues. Les créatures déjà en jeu gardent leur logique de siège. */
	void StopSiege();

	bool IsSieging() const { return bSieging; }

	/**
	 * Active/désactive la chorégraphie « tourne autour puis charge » : sur les créatures déjà en
	 * jeu ET sur les prochaines. Permet de comparer les deux feelings sans relancer (/siege circle).
	 */
	void SetCirclingEnabled(bool bEnabled);

	bool IsCirclingEnabled() const { return bCirclingEnabled; }

	/** État de combat des N premières créatures vivantes (cheat /siege debug). */
	TArray<FString> GetDebugReport(int32 MaxLines = 3);

	// --- Réglages (tuning code, non sauvegardés) ----------------------------

	/** Intervalle (s) entre deux vagues. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	float SpawnInterval = 2.f;

	/** Rayon (cm) du cercle de spawn autour de l'origine du siège. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	float SpawnRadius = 800.f;

	/** Garde-fou : au-delà de ce nombre de créatures de siège vivantes, on arrête de spawner. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	int32 MaxAlive = 60;

	/** Classe spawnée (le hog du jeu, résolu en code dans le constructeur). */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Siege")
	TSubclassOf<AFGCreature> CreatureClass;

protected:
	// AModSubsystem exige d'appeler Super sur BeginPlay/EndPlay.
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Callback du timer : fait apparaître une vague et la focus sur le bâtiment le plus proche. */
	void SpawnWave();

	/** Bâtiment (AFGBuildable) le plus proche d'Origin, sans limite de distance. Null si aucun. */
	AActor* FindNearestBuilding(const FVector& Origin) const;

	/** Point autour duquel les vagues apparaissent (position du joueur au lancement). */
	FVector SiegeOrigin = FVector::ZeroVector;

	/** Nombre de créatures par vague. */
	int32 CountPerWave = 3;

	/** Le siège tourne-t-il ? */
	bool bSieging = false;

	/** Chorégraphie cercle+charge appliquée aux créatures spawnées (piloté par /siege circle). */
	bool bCirclingEnabled = true;

	/** Créatures de siège spawnées (weak : servent au comptage pour MaxAlive). */
	TArray<TWeakObjectPtr<AFGCreature>> Spawned;

	FTimerHandle WaveTimerHandle;
};
