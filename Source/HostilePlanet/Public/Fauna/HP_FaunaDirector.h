#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "Templates/SubclassOf.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_FaunaDirector.generated.h"

class AFGCreature;
class AFGCreatureSpawner;

/**
 * Ce qu'on retire à une créature de benchmark — des drapeaux COMBINABLES (#70).
 *
 * ⚠️ COMBINABLES ET NON CUMULATIFS, ET C'EST TOUT L'INTÉRÊT. Le premier jet proposait une échelle
 * descendante (full → noai → nomove → noanim → static) : elle mesure bien où passe le temps, mais
 * elle ne sait pas répondre à la seule question qui décide du GAMEPLAY — « est-ce que je peux avoir
 * mille créatures qui se DÉPLACENT vraiment, si elles n'animent pas ? ». Cette configuration-là
 * n'est nulle part sur l'échelle : elle garde l'IA et le navmesh, et ne retire que l'animation.
 *
 * Chaque drapeau se pose indépendamment ; `/fauna bench 1000 30 noanim` garde donc tout le reste.
 *
 * ⚠️ CE N'EST PAS UNE IMPLÉMENTATION DES SILHOUETTES DE #76, c'est la mesure qui décide de leur
 * forme. On démonte une créature du jeu ; on ne construit aucun rendu nouveau.
 */
enum class EHP_BenchStrip : uint8
{
	None        = 0,
	/** Ni controller ni behavior tree : retire l'IA et les requêtes de navmesh. */
	NoAI        = 1 << 0,
	/** `CharacterMovementComponent` désactivé : retire les balayages de collision et tests de sol. */
	NoMove      = 1 << 1,
	/** Évaluation d'animation coupée : retire l'anim graph et le skinning. */
	NoAnim      = 1 << 2,
	/** Collision d'acteur coupée. */
	NoCollision = 1 << 3,
	/** Tick d'acteur coupé. */
	NoTick      = 1 << 4,
};
ENUM_CLASS_FLAGS(EHP_BenchStrip);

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
	AHP_FaunaDirector();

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

	// --- Benchmark (#70) -------------------------------------------------------

	/**
	 * Fait naître `Count` créatures en anneau autour de `Center`, pour MESURER ce qu'elles coûtent.
	 *
	 * TOUT LE PLAN DU DIRECTOR REPOSE SUR UN SEUL CHIFFRE DUR — `mMaxNumCreatures = 20`, le plafond
	 * de Coffee Stain — et sur des estimations déduites de l'architecture pour tout le reste. Le
	 * budget d'instanciation de #73, la distance d'instanciation, et l'ambition des hordes de #76 en
	 * dépendent tous. Les mesurer coûte une commande ; les deviner coûterait une refonte.
	 *
	 * Créatures NUES, sans composant de siège : on mesure le coût d'une `AFGCreature` (skeletal mesh,
	 * CharacterMovementComponent, navmesh), pas celui de notre logique par-dessus.
	 *
	 * ⚠️ ET ÇA RÉPOND À UNE QUESTION DE #68 : le plafond du jeu s'applique-t-il à NOS spawns ?
	 * Faire naître 50 créatures puis compter trente secondes plus tard tranche — si le compte
	 * retombe à 20, le subsystem nous plafonne aussi, et #73 comme #76 changent de nature.
	 */
	int32 SpawnBenchmarkCreatures(const FVector& Center, int32 Count, float RadiusCm,
		EHP_BenchStrip Strip = EHP_BenchStrip::None);

	/** Créatures hostiles vivantes actuellement chargées. C'est la mesure qui compte après un bench. */
	int32 CountHostileCreatures() const;

	/**
	 * Pourquoi le dernier `bench` a rendu moins de créatures que demandé.
	 *
	 * Un effectif amputé en silence est un benchmark qui MENT : on croit mesurer 300 créatures
	 * alors qu'il y en a 40, et tous les chiffres qui suivent sont faux. « Sans sol » désigne
	 * presque toujours une cellule de world partition non chargée — c'est-à-dire un rayon trop
	 * grand pour l'endroit où l'on se tient.
	 */
	int32 GetLastBenchNoGround() const { return LastBenchNoGround; }
	int32 GetLastBenchRefused() const { return LastBenchRefused; }

	/**
	 * Classe utilisée par le benchmark (le hog du jeu, résolue en code dans le constructeur).
	 *
	 * ⚠️ `ConstructorHelpers` UNIQUEMENT dans le constructeur : ailleurs, ça compile et ça plante
	 * fatalement au chargement. Piège déjà payé par le mod.
	 */
	UPROPERTY(EditDefaultsOnly, BlueprintReadOnly, Category = "HostilePlanet|Fauna")
	TSubclassOf<AFGCreature> BenchCreatureClass;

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

	/**
	 * Recompte les créatures chargées, à 1 Hz, et rafraîchit le HUD.
	 *
	 * ⚠️ SÉPARÉ DU BALAYAGE D'INVENTAIRE, et actif MÊME QUAND LE DIRECTOR EST INERTE : le compteur
	 * de créatures sert au benchmark (#70), qui n'a aucune raison d'allumer l'inventaire des
	 * spawners pour compter des mobs.
	 *
	 * ⚠️ ET SURTOUT PAS DANS LE FOURNISSEUR SLATE : celui-ci est appelé à CHAQUE FRAME, et compter
	 * les créatures demande de parcourir les acteurs du monde. À 60 fps sur une carte avec une
	 * usine, ce serait le HUD de mesure qui ferait chuter la mesure.
	 */
	void CountTick();

	FTimerHandle CountTimerHandle;

	/** Dernier comptage connu. Le HUD lit CETTE valeur, il ne recompte jamais. */
	int32 CachedCreatureCount = 0;

	int32 LastBenchNoGround = 0;
	int32 LastBenchRefused = 0;

	/**
	 * Temps de frame lissé (s), mis à jour par le fournisseur de HUD.
	 *
	 * Lissage exponentiel : la valeur brute saute trop pour être lue à l'œil, et c'est justement
	 * pendant les mesures qu'on a besoin d'un nombre stable.
	 */
	float SmoothedDeltaTime = 0.f;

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
