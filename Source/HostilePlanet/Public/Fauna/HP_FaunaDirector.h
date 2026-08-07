#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_FaunaDirector.generated.h"

class AFGCreatureSpawner;

/**
 * Ce que le mod retient d'un spawner vanilla.
 *
 * ⚠️ INDEXÉ PAR `FObjectKey` ET NON PAR LE CHEMIN D'OBJET (`MakeNestKey`), contrairement au reste du
 * mod. `FObjectKey` se construit sans jamais DÉRÉFÉRENCER l'objet, là où `GetPathName()` remonte
 * toute la chaîne d'Outers — sur un spawner dont la cellule est en train d'être déchargée, cette
 * remontée touche de la mémoire qui part. C'est le premier suspect du crash du 2026-08-07, et de
 * toute façon la bonne structure ici : à ce stade on veut compter des spawners, pas les retrouver
 * d'une session à l'autre. La clé stable redeviendra nécessaire en #72, pour les ancres.
 */
USTRUCT()
struct FHP_SpawnerEntry
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<AFGCreatureSpawner> Spawner;

	/**
	 * Population d'origine, photographiée AVANT qu'on y touche. Sans elle, `/fauna pop off` ne
	 * saurait pas quoi remettre : `mNumberOfCreatures` n'est pas `SaveGame`.
	 */
	FInt32Interval OriginalPopulation = FInt32Interval(0, 0);

	bool bPopulationCaptured = false;

	/** Population actuellement forcée à zéro par nous. */
	bool bZeroed = false;
};

/**
 * Le director de faune : le mod reprend l'autorité sur les créatures hostiles (#67).
 *
 * À CE STADE IL NE FAIT QUE LA MOITIÉ NÉGATIVE DU TRAVAIL (#69) — savoir quels spawners existent,
 * et empêcher le jeu de faire naître quoi que ce soit. Le peuplement en propre (#72, #73) arrive
 * ensuite ; il ne servirait à rien tant que le jeu spawne dans notre dos.
 *
 * ⚠️ IL DÉMARRE INERTE, ET C'EST DÉLIBÉRÉ (2026-08-07). Le premier jet démarrait tout seul et
 * plantait le jeu ~5 s après le début de partie, dans notre propre code — impossible à situer depuis
 * une pile sans symboles, et surtout impossible à BISECTER : chaque hypothèse coûtait un Ship et un
 * rechargement de partie. Rien ne tourne donc plus sans qu'on l'ait demandé (`/fauna on`), ce qui
 * transforme un crash au chargement en crash À LA DEMANDE : la commande qui plante EST le coupable.
 *
 * POURQUOI TROIS LEVIERS SÉPARÉS — inventaire, blocage, filet population s'activent indépendamment
 * pour que le test dise LEQUEL casse, et plus tard lequel a fait le travail. Les trois allumés
 * d'emblée, « plus rien n'apparaît » ne prouve rien sur le mécanisme.
 */
UCLASS()
class HOSTILEPLANET_API AHP_FaunaDirector : public AModSubsystem
{
	GENERATED_BODY()

public:
	static AHP_FaunaDirector* Get(const UObject* WorldContext);

	// --- Ce que les hooks demandent -------------------------------------------
	// Un hook natif est global au processus : il ne peut pas garder d'état, et doit retrouver le
	// director depuis le contexte de monde de l'objet hooké. Même contrat que la grille de menace.

	/**
	 * Le jeu a-t-il le droit de faire naître ses créatures ?
	 *
	 * ⚠️ SENS POSITIF, ET C'EST VOLONTAIRE : `true` = comportement vanilla intact, `false` = le mod
	 * annule les naissances. Le premier jet nommait ce drapeau « bBlockVanillaSpawn », si bien que
	 * `/fauna vanilla on` COUPAIT la faune du jeu — l'inverse de ce que la commande a l'air de dire.
	 * Un interrupteur nommé d'après ce qu'il empêche se lit à contresens à chaque relecture.
	 */
	bool IsVanillaSpawnEnabled() const { return bVanillaSpawnEnabled; }

	/** Un appel de spawn vient d'être annulé. `bSingle` distingue les deux points d'entrée. */
	void NotifyVanillaSpawnBlocked(bool bSingle);

	// --- Pilotage (`/fauna`) ---------------------------------------------------

	/** Allume/éteint l'inventaire : délégués + balayage périodique. Éteint, le director ne fait RIEN. */
	void SetActive(bool bActive);

	bool IsActive() const { return bActive; }

	/** Un seul balayage, tout de suite. C'est le cheat de bisection : il plante ou il ne plante pas. */
	int32 SweepOnce();

	/** `true` = le jeu spawne normalement ; `false` = le mod annule ses naissances. */
	void SetVanillaSpawnEnabled(bool bEnabled);

	/** Active/coupe le filet de population. En le coupant, les valeurs d'origine sont rendues. */
	void SetZeroSpawnerPopulation(bool bZero);

	bool IsZeroingSpawnerPopulation() const { return bZeroSpawnerPopulation; }

	/** Ce qu'un passage de `/fauna kill` a rencontré. Sert à dire POURQUOI il n'a rien tué. */
	struct FKillReport
	{
		int32 Seen = 0;         // créatures parcourues
		int32 Passive = 0;      // épargnées : faune non agressive
		int32 OutOfRange = 0;   // hors du rayon demandé
		int32 Killed = 0;       // détruites
		int32 Failed = 0;       // `Destroy()` a refusé
	};

	/**
	 * Détruit les créatures HOSTILES actuellement chargées. Rayon <= 0 = toutes.
	 *
	 * POURQUOI C'EST INDISPENSABLE AU TEST DE LA COUPURE — couper le spawn empêche les NAISSANCES,
	 * ça ne tue personne. Sur une carte déjà parcourue, la faune existante reste en place et « je
	 * vois encore des hogs » ne prouve rien. Faire le vide rend l'observation lisible : ce qui
	 * réapparaît ensuite est ce que le jeu a fait naître MALGRÉ nous.
	 *
	 * ⚠️ « HOSTILE » SE LIT SUR `IsPassiveCreature()`, PAS SUR LA CLASSE. Le premier jet filtrait sur
	 * `IsA<AFGEnemy>()` et ne tuait rien : `AFGEnemy` est une classe **abstraite** dont on a DÉDUIT
	 * (jamais vérifié) que les Blueprints du jeu héritaient. `mIsPassiveCreature` est le drapeau que
	 * le jeu consulte lui-même pour décider si une créature agresse — c'est donc lui qui fait
	 * autorité. La classe reste testée en plus, à titre de filet.
	 *
	 * ⚠️ ET ON PARCOURT LE MONDE, PAS LE REGISTRE DU JEU. `GetAllCreatures()` dépend de
	 * `RegisterCreature`, dont on n'a jamais observé le comportement (stub vide) : si une créature
	 * n'y est pas, elle serait invisible pour nous sans que rien ne le dise. Un `TActorIterator` est
	 * plus cher, mais c'est un cheat ponctuel et il ne peut RIEN rater de ce qui est chargé.
	 */
	FKillReport KillHostileCreatures(const FVector& Center, float RadiusCm);

	/** Spawners connus, chargés ou non — c'est ce qui prouve que l'inventaire fonctionne. */
	int32 GetKnownSpawnerCount() const { return Inventory.Num(); }

	/** Spawners actuellement chargés en mémoire (les autres sont dans une cellule déchargée). */
	int32 GetLoadedSpawnerCount() const;

	int32 GetBlockedSpawnCalls() const { return BlockedSpawnCalls; }
	int32 GetBlockedSingleCalls() const { return BlockedSingleCalls; }
	int32 GetZeroedSpawnerCount() const;

	/** Lignes de `/fauna list`. */
	TArray<FString> GetReport() const;

	/**
	 * Lignes de `/fauna diag` : teste toute la chaîne dont dépend le contrôle de la faune, dans
	 * l'ordre où elle peut casser. Les lignes fautives portent « <-- CAUSE ».
	 */
	TArray<FString> GetDiagnostics() const;

	/**
	 * Inventaire actif ? ⚠️ FAUX PAR DÉFAUT — voir le commentaire de classe : le director démarre
	 * inerte tant que le crash du 2026-08-07 n'est pas situé.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna")
	bool bActive = false;

	/**
	 * Le jeu fait-il naître sa faune ? VRAI par défaut = on ne touche à rien tant qu'on n'a pas
	 * demandé. Voir `IsVanillaSpawnEnabled` pour le sens du drapeau.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna")
	bool bVanillaSpawnEnabled = true;

	/** Filet : forcer la population des spawners à (0,0). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna")
	bool bZeroSpawnerPopulation = false;

	/**
	 * Période (s) du balayage d'inventaire.
	 *
	 * Répété et pas fait une fois : les délégués ne préviennent que des spawners qui s'enregistrent
	 * APRÈS nous, et `mNumberOfCreatures` n'est pas `SaveGame` — le filet est donc à réappliquer
	 * tant que le monde charge de nouvelles cellules.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna")
	float SweepInterval = 5.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Le jeu vient de charger un spawner. */
	void OnSpawnerRegistered(AFGCreatureSpawner* Spawner);

	/** Le jeu vient de décharger un spawner : on garde l'entrée, on perd juste le pointeur. */
	void OnSpawnerUnregistered(AFGCreatureSpawner* Spawner);

	/** Ajoute au registre si inconnu, et applique la politique courante. */
	void TrackSpawner(AFGCreatureSpawner* Spawner);

	/** Callback du timer. */
	void SweepTick();

	/** Applique (ou retire) le zéro de population sur une entrée. */
	void ApplyPopulationPolicy(FHP_SpawnerEntry& Entry);

	/** Recalcule le texte du HUD. Le fournisseur Slate, lui, est appelé à chaque frame. */
	void RefreshHudCache();

	TMap<FObjectKey, FHP_SpawnerEntry> Inventory;

	/** Poignées des délégués du `AFGCreatureSubsystem`, à retirer en EndPlay. */
	FDelegateHandle SpawnerRegisteredHandle;
	FDelegateHandle SpawnerUnregisteredHandle;

	FTimerHandle SweepTimerHandle;

	int32 BlockedSpawnCalls = 0;
	int32 BlockedSingleCalls = 0;

	/** Balayages effectués — dire « 0 » distingue « ça n'a jamais tourné » de « ça ne trouve rien ». */
	int32 SweepCount = 0;

	TArray<FString> FaunaHudCache;
};
