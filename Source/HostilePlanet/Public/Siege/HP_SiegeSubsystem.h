#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "HP_SiegeSubsystem.generated.h"

class AFGCreature;

/**
 * Photo d'une créature de siège au moment de la sauvegarde.
 *
 * La créature elle-même (Char_Hog = AFGCreature) est déjà sérialisée par le jeu ; ce qu'on
 * perd au reload, c'est son UHP_SiegeComponent (créé au runtime, jamais sauvegardé) et son
 * controller (les AController ne sont pas sauvegardés, et sans spawner personne ne les
 * re-possède). On sauvegarde donc ICI, côté subsystem, de quoi re-attacher le composant au
 * chargement — lequel refera spawner le controller via EnsureController().
 */
USTRUCT()
struct FHPSiegeCreatureSaveData
{
	GENERATED_BODY()

	/** Référence restaurable : la créature est elle-même dans la sauvegarde. */
	UPROPERTY(SaveGame)
	TObjectPtr<AFGCreature> Creature = nullptr;

	/** Destination de marche (point B) du composant au moment de la sauvegarde. */
	UPROPERTY(SaveGame)
	FVector MarchTarget = FVector::ZeroVector;

	/** Chorégraphie cercle+charge active sur cette créature. */
	UPROPERTY(SaveGame)
	bool bUseCirclingBehavior = true;
};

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
 *
 * Persistance (même pattern que AHP_ThreatSubsystem) : les créatures déjà posées reprennent leur
 * assaut après un reload — PreSaveGame photographie les créatures vivantes dans SavedCreatures,
 * PostLoadGame leur re-attache un UHP_SiegeComponent. Les VAGUES, elles, ne reprennent pas :
 * /siege est un cheat, en attendant un vrai spawner physique posé dans le monde.
 */
UCLASS()
class HOSTILEPLANET_API AHP_SiegeSubsystem : public AModSubsystem, public IFGSaveInterface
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

	/**
	 * UN groupe, envoyé d'`Origin` vers `TargetLocation`. Pas de timer, pas de vague suivante.
	 *
	 * C'est la porte d'entrée des nids (#35) : `/siege` est un cheat qui pilonne en boucle depuis
	 * le joueur, tandis qu'une attaque de nid est un ÉVÉNEMENT fini, parti d'un endroit précis
	 * vers un autre. Les deux partagent tout le reste — spawn, chorégraphie, ciblage de bâtiment.
	 *
	 * La dissociation origine/cible est le vrai apport : jusqu'ici les créatures apparaissaient
	 * autour du joueur ET visaient ce qu'il y avait autour de lui. Là elles sortent du nid et
	 * marchent vers la cellule visée, ce qui donne enfin une DIRECTION à une attaque.
	 *
	 * @param OnSpawned  Rappelé pour CHAQUE créature au moment où elle apparaît. Optionnel.
	 * @return nombre de créatures effectivement spawnées (0 si le plafond MaxAlive est atteint).
	 */
	int32 LaunchAssault(const FVector& Origin, const FVector& TargetLocation, int32 Count,
		TFunction<void(AFGCreature*)> OnSpawned = nullptr);

	/** Créatures encore en attente d'apparition (spawn étalé). Pour le HUD et les cheats. */
	int32 GetPendingSpawnCount() const { return PendingSpawns.Num(); }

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

	// --- IFGSaveInterface (calqué sur AHP_ThreatSubsystem) -------------------

	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }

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

	/** Délai (s) entre deux apparitions d'un même groupe (spawn étalé, #36). ~2 frames à 60 fps. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	float SpawnStagger = 0.033f;

	/**
	 * Ré-attacher un `UHP_SiegeComponent` aux créatures restaurées d'une sauvegarde ? ÉTEINT (2026-08-07).
	 *
	 * POURQUOI ÉTEINT — c'est ce qui fait tourner `UpdateSiege()` sur des créatures sorties d'une
	 * sauvegarde, et c'est dans cette boucle que le jeu plante une seconde après le début de partie
	 * (pile symbolisée : `UHP_SiegeComponent::UpdateSiege` + `AHP_Creature::EnsurePersistent`).
	 * Éteint, une partie rechargée se charge et se joue ; les hogs déjà posés redeviennent de la
	 * faune inerte au lieu de reprendre leur assaut.
	 *
	 * Séparé de la persistance (`AHP_Creature::SetPersistenceEnabled`) EXPRÈS : les deux sont dans la
	 * même pile, et les rallumer un par un (`/siege restore on`, `/siege persist on`) est ce qui
	 * désignera le vrai coupable au lieu de le deviner.
	 *
	 * ⚠️ Lu pendant `PostLoadGame` : le changer en jeu n'agit qu'au PROCHAIN chargement de partie.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Siege")
	bool bRestoreCreaturesOnLoad = false;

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

	/**
	 * Photo des créatures vivantes, remplie dans PreSaveGame et relue dans PostLoadGame.
	 * Ce n'est PAS la source de vérité au runtime (c'est Spawned) : juste le tampon de
	 * sérialisation qui permet de re-attacher les UHP_SiegeComponent après un reload.
	 */
	UPROPERTY(SaveGame)
	TArray<FHPSiegeCreatureSaveData> SavedCreatures;

	FTimerHandle WaveTimerHandle;

	// --- Spawn étalé (#36) ---------------------------------------------------
	// Faire apparaître six créatures dans le même tick se voit comme un pic de frame : six
	// acteurs, six controllers, six composants, six requêtes de navigation d'un coup. On les
	// étale sur quelques frames — le joueur ne voit pas la différence à l'écran, le profileur si.

	/** Une apparition en attente : tout ce qu'il faut pour la réaliser plus tard. */
	struct FHP_PendingSpawn
	{
		FVector Location = FVector::ZeroVector;
		FVector MarchTarget = FVector::ZeroVector;
		bool bCircling = true;

		/**
		 * Rappelé à l'apparition, pour que l'appelant sache QUELLE créature est née de SON assaut.
		 *
		 * Une `TFunction` et pas un pointeur vers l'appelant : le siège n'a aucune raison de
		 * connaître les vagues (#50), et c'est bien lui qui doit rester le socle commun au cheat
		 * `/siege`, aux nids et aux vagues. Le spawn étant ÉTALÉ sur plusieurs frames, l'appelant
		 * ne peut pas récupérer ses créatures au retour de LaunchAssault : elles n'existent pas
		 * encore.
		 */
		TFunction<void(AFGCreature*)> OnSpawned;
	};

	TArray<FHP_PendingSpawn> PendingSpawns;

	/** Fait apparaître UNE créature en attente. Rappelé tant qu'il en reste. */
	void ProcessPendingSpawn();

	/** Réalise une apparition (spawn + composant de siège). */
	AFGCreature* SpawnAssaultCreature(const FHP_PendingSpawn& Pending);

	FTimerHandle PendingSpawnTimerHandle;
};
