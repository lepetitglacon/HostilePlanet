#pragma once

#include "CoreMinimal.h"
#include "UObject/ObjectKey.h"
#include "UObject/SoftObjectPtr.h"
#include "Templates/SubclassOf.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "Fauna/HP_CreatureGroup.h"
#include "HP_FaunaDirector.generated.h"

class AFGCreature;
class AFGCreatureSpawner;

/**
 * L'issue d'une vague QUI N'EXISTE PLUS. Le groupe est supprimé à la seconde où l'assaut se
 * résout ; sans cette trace, le HUD n'aurait rien à animer — ni coche verte, ni bilan des
 * bâtiments. Runtime pur, quelques secondes de vie (voir `FHP_WaveBanner::OutcomeHoldSeconds`).
 */
struct FHP_WaveOutcome
{
	FName Key;
	bool bWon = false;
	int32 Broken = 0;
	int32 Damaged = 0;
	/** Temps monde de la résolution : c'est lui qui donne son âge à l'animation. */
	float Time = 0.f;
};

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
class HOSTILEPLANET_API AHP_FaunaDirector : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:

	// --- Cycle de vie du controller d'une créature — PROPRIÉTAIRE UNIQUE ------
	//
	// RÈGLE : **un controller vit aussi longtemps que sa créature.** Il n'est jamais détruit tant
	// que le pawn existe ; on l'endort et on le réveille.
	//
	// POURQUOI (crash du 2026-08-08, ~1 600 avertissements puis mort dans AIModule). La
	// rétrogradation de forme détruisait le controller alors que la créature, elle, survivait. Or
	// les `UFGAction` d'une créature gardent un `mController`, et l'API du jeu ne permet PAS de le
	// repointer : `InitializeAction` refuse de travailler dès que l'action a quitté
	// `EAS_Uninitialized` et ne touche jamais ce champ. La garde `Action->GetController() !=
	// Controller` restait donc vraie pour toujours — d'où la boucle d'avertissements — et surtout
	// les actions continuaient de pointer un controller **mort**. Le behavior tree finissait par en
	// exécuter une.
	//
	// Endormir au lieu de détruire supprime la classe de bug entière : il n'y a plus jamais de
	// « nouveau controller » auquel rattacher quoi que ce soit.

	/**
	 * Endort le controller d'une créature : plus d'IA, mais il reste en vie et attaché.
	 *
	 * On arrête la logique du cerveau **sans le détruire**. La prise en main du siège suit
	 * désormais la même recette (elle détruisait le brain, ce qui imposait un controller neuf au
	 * relâchement — la source du crash AIModule des stingers, 2026-08-09).
	 */
	static void SleepController(class AFGCreature* Creature);

	/**
	 * Réveille le controller d'une créature, ou lui en donne un s'il n'en a jamais eu.
	 *
	 * C'est le SEUL endroit du mod qui a le droit d'appeler `SpawnDefaultController`.
	 */
	static void WakeController(class AFGCreature* Creature);

	/**
	 * Dernier recours avant de détruire un controller (créature qui disparaît pour de bon) :
	 * annule toutes ses actions, pour qu'aucune ne garde une référence morte.
	 */
	static void CancelAllActions(class AFGCreature* Creature);
	AHP_FaunaDirector();

	static AHP_FaunaDirector* Get(const UObject* WorldContext);

	// Begin IFGSaveInterface — même patron que AHP_NestDirector : TMap en jeu, TArray aplati dans
	// la sauvegarde. ⚠️ `ShouldSave` doit être `const`, sans quoi la compilation échoue avec un
	// message peu parlant.
	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	// End IFGSaveInterface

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

	// --- Interrupteur maître (`/hp on|off`) ------------------------------------
	// La convention « tout démarre éteint » a payé sa dette de bisection ; taper quatre commandes
	// à chaque session est le prix qu'on ne veut plus payer. Le maître bascule TOUS les leviers de
	// la faune d'un coup, et il est SAUVEGARDÉ : une fois par partie, plus jamais ensuite — au
	// rechargement, il se réarme seul (2 s après BeginPlay, jamais dans PostLoadGame). Les leviers
	// fins restent : `/hp off` puis l'allumage brique par brique redonne l'outil de bisection.

	/** Bascule inventaire + coupure vanilla + peuplement + fenêtre, et retient le choix en sauvegarde. */
	void SetMasterEnabled(bool bEnabled);

	bool IsMasterEnabled() const { return bMasterEnabled; }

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

	/** Ce qu'un passage de `/fauna loot clean` a rencontré. Sert à dire POURQUOI il n'a rien vidé. */
	struct FLootCleanReport
	{
		int32 Pickups = 0;          // objets de butin AU SOL détruits (nés en cours de jeu)
		int32 PickupsOutOfRange = 0;// laissés au sol : hors du rayon demandé
		int32 Seen = 0;             // créatures parcourues
		int32 Passive = 0;          // épargnées : faune non agressive (le doggo garde son butin)
		int32 Stripped = 0;         // instances qui avaient un drop de mort, désormais vide
		int32 Attached = 0;         // butins physiquement attachés au corps, détruits
		int32 Species = 0;          // espèces (CDO) neutralisées : les prochains spawns ne droppent rien
		bool bPropertyFound = true; // faux : `mItemToDrop` introuvable (version du jeu) — le strip n'a rien touché
	};

	/**
	 * Fait le vide du butin des mobs. Rayon <= 0 = toute la zone chargée.
	 *
	 * TROIS NIVEAUX. (1) LE SOL — le cas qui a motivé la commande : des centaines de carcasses de
	 * hogs accumulées par les tests de vagues. On détruit tout `AFGItemPickup` NÉ EN COURS DE JEU ;
	 * un acteur chargé depuis la carte porte `RF_WasLoaded`, et ces pickups PLACÉS (limaces,
	 * baies…) sont du contenu du monde, pas des déchets de test — ils sont épargnés. Le rayon ne
	 * s'applique qu'ici. (2) Les instances chargées : leur `mItemToDrop` est vidé, plus de drop à
	 * leur mort ; le butin attaché au corps (`UFGAttachedLootComponent`) est détruit. (3) Le CDO de
	 * chaque espèce chargée, sinon la vague suivante renaît avec son butin — mais une espèce dont
	 * la CLASSE se charge APRÈS le passage revient butin compris : re-passer la commande reste le
	 * filet. Effet session : un redémarrage du jeu restaure les drops.
	 *
	 * ⚠️ `mItemToDrop` EST PROTECTED, ET LES ESPÈCES SONT DES BLUEPRINTS DU JEU : ni accès direct,
	 * ni sous-classe. Réflexion UPROPERTY, comme `GetPopulationPtr` — et l'échec de résolution est
	 * REMONTÉ (`bPropertyFound`) plutôt qu'avalé, pour qu'une mise à jour du jeu qui renomme la
	 * propriété se voie dans le chat au lieu de « marcher » en silence.
	 */
	FLootCleanReport CleanCreatureLoot(const FVector& Center, float RadiusCm);

	// --- Peuplement numérique (#72) --------------------------------------------
	// La moitié POSITIVE du travail : la planète se peuple de mobs qui n'existent qu'en RAM,
	// rangés en groupes ancrés sur les nids. Aucun acteur n'est créé ici — l'instanciation
	// est #73. Comme tout le reste du director, ça démarre ÉTEINT et s'allume à la main
	// (`/fauna groups on`) : c'est l'outil de bisection qui a permis de situer le crash du
	// 2026-08-07, on ne le jette pas maintenant.

	/** Allume/éteint la création de groupes (au fil des balayages) et la vie numérique (naissances). */
	void SetPopulateGroups(bool bPopulate);

	bool IsPopulatingGroups() const { return bPopulateGroups; }

	int32 GetGroupCount() const { return Groups.Num(); }

	/** Somme des `Mobs.Num()` — l'effectif n'est JAMAIS stocké, toujours dérivé. */
	int32 GetTotalMobCount() const;

	/**
	 * Retire `Count` records, en tourniquet sur les groupes. C'est le cheat qui prouve les deux
	 * moitiés de la vie numérique : la perte (record retiré, jamais un compteur décrémenté) et la
	 * repopulation qu'on observe ensuite sur `/fauna list`.
	 */
	int32 CullMobs(int32 Count);

	// --- Cibles numériques pour la défense (#110) ----------------------------------------

	/**
	 * Position de chaque mob SANS acteur, résolue en « groupe + offset ».
	 *
	 * C'est ce qui permet à une tourelle hors champ de tirer sur quelque chose : loin du joueur, une
	 * vague est une liste de records, pas des acteurs. Le ciblage (#54) appelle ceci une fois par
	 * tick, pas une fois par tourelle.
	 *
	 * Ne rend QUE la forme `Numeric` : les autres ont un acteur, que le ciblage indexe déjà par son
	 * parcours du monde. Rendre les deux ferait tirer deux fois sur le même mob.
	 */
	void CollectNumericMobs(TArray<FHP_MobLocation>& OutMobs) const;

	/** Ce qu'un tir sur record a donné. `Gone` ≠ raté : la cible n'existe PLUS, l'appelant doit la lâcher. */
	enum class ERecordDamage : uint8
	{
		Gone,    // record introuvable ou promu en acteur : plus rien à viser ici
		Damaged, // touché, vivant
		Killed,  // touché, mort — record retiré du groupe
	};

	/**
	 * Inflige `Damage` à un record.
	 *
	 * Le résultat distingue `Gone` de `Damaged` parce que le target-until-death (#111) en dépend :
	 * sans cette distinction, une tourelle verrouillée sur un record tué par une voisine garderait
	 * une cible fantôme — position figée, à portée pour toujours, tir dans le vide à chaque cycle.
	 *
	 * Un record jamais blessé porte `Health < 0` — « pleine santé quelle qu'elle soit ». On ne
	 * connaît pas les PV max d'une espèce sans charger sa classe : la première blessure écrit donc
	 * la valeur APPRISE (voir `GetSpeciesMaxHealth`), à défaut le plancher configuré.
	 */
	ERecordDamage DamageMobRecord(FName GroupKey, uint64 MobId, float Damage);

	/**
	 * Index d'espèce d'une classe de créature : correspondance exacte d'abord, puis en remontant
	 * les classes parentes (Char_AlphaHog → Char_Hog). Introuvable = 0 (hog), et compté — un repli
	 * silencieux ferait passer un trou de la table pour une carte peuplée de hogs.
	 *
	 * Public depuis #111 : le ciblage résout l'espèce de chaque candidat-acteur à l'indexation,
	 * pour que les politiques de tourelle puissent prioriser ou ignorer par espèce.
	 */
	uint8 ResolveSpeciesIndex(const UClass* CreatureClass);

	/**
	 * PV max d'une espèce, APPRIS dès qu'un mob de cette espèce a été instancié une fois dans la
	 * partie ; `NumericFallbackMaxHealth` tant que rien n'a été observé.
	 *
	 * Apprendre vaut mieux que coder en dur : une valeur fixe amputerait un alpha et rendrait les
	 * petites espèces increvables, et charger la classe pour lire ses PV mettrait un chargement
	 * synchrone dans la boucle de tir.
	 */
	float GetSpeciesMaxHealth(uint8 SpeciesIndex) const;

	/** PV prêtés à une espèce dont aucun individu n'a encore été vu en acteur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna")
	float NumericFallbackMaxHealth = 100.f;

	/** Mobs numériques tués par la défense depuis le début de la partie (diagnostic). */
	int32 GetNumericKillCount() const { return NumericKills; }

	/** Taille de la file d'instanciation — le chiffre qui trahit une spirale de spawns ratés. */
	int32 GetPendingSpawnCount() const { return PendingSpawns.Num(); }

	/** Lignes de `/fauna groups` : les premiers groupes, puis le total. */
	TArray<FString> GetGroupReport(int32 MaxGroups = 12) const;

	/** Peuplement actif ? FAUX par défaut, comme tout le director (voir le commentaire de classe). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Groups")
	bool bPopulateGroups = false;

	/** Rayon (cm) du tirage des offsets de formation autour de l'ancre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Groups")
	float FormationRadius = 3000.f;

	/**
	 * Secondes entre deux naissances dans un groupe sous son effectif cible. Lent à dessein : la
	 * repopulation est une pression de fond, pas un robinet — un groupe décimé doit rester décimé
	 * assez longtemps pour que le nettoyage ait valu quelque chose.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Groups")
	float GroupBirthInterval = 45.f;

	// --- Pilotage boids (#76, étape 3) -----------------------------------------
	// Le mod ne crée JAMAIS de AFGCreatureController (87 % du coût mesuré, #70) : c'est donc lui
	// qui déplace les créatures, par boids, en poussant le CharacterMovementComponent.

	/**
	 * Cheat de l'étape 3 : pilote les créatures de benchmark `noai` vers une destination.
	 * C'est la preuve que des créatures SANS controller avancent en formation.
	 */
	void SetSteerTest(const FVector& Destination);

	void StopSteerTest();

	bool IsSteerTestActive() const { return bSteerTestActive; }

	int32 GetSteerTestCreatureCount() const;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Steering")
	float SteerMaxSpeed = 450.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Steering")
	float SteerSeparationRadius = 400.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Steering")
	float SteerNeighborRadius = 1200.f;

	// --- Fenêtre d'instanciation (#73, #76 — étapes 4 à 6) ---------------------
	// La fenêtre se juge au GROUPE, la promotion se fait PAR MOB, sous un budget en millisecondes.
	// Comme tout le director : ÉTEINT par défaut, `/fauna window on` pour armer.

	/** Allume/éteint tout le système fenêtre : évaluation, spawns, ré-absorption. OFF ré-absorbe tout. */
	void SetWindowEnabled(bool bEnabled);

	bool IsWindowEnabled() const { return bWindowEnabled; }

	/** Répartition des formes, toujours DÉRIVÉE des records — jamais des compteurs. */
	void GetFormCounts(int32& OutNumeric, int32& OutVisual, int32& OutInstantiated, int32& OutVanilla) const;

	/** Poids (ms) d'une forme au barème du budget. */
	float GetFormCostMs(EHP_MobForm Form) const;

	/** Coût estimé (ms) des acteurs vivants, au barème du budget. */
	float GetEstimatedCostMs() const;

	/** Acteurs détruits par le JEU (timer d'orphelin...) sans notre accord. Doit rester ~0. */
	int32 GetExternallyDestroyedCount() const { return ExternallyDestroyedCount; }

	// --- Compteurs de perf (#81/#83) : où passe le temps du director ---------
	// La question qu'ils départagent : à 500 mobs Visual, est-ce le CALCUL des boids qui coûte
	// (grille dégénérée en foule dense) ou l'APPLICATION du mouvement (CharacterMovementComponent
	// complet par mob par frame, derrière AddMovementInput) ? BoidsSec mesure le premier ;
	// SteerSec - BoidsSec, la collecte + application ; et ce que la frame paie AU-DELÀ de
	// TickSec, c'est le moteur qui l'absorbe (mouvement, collision, rendu des acteurs) — le
	// résidu se lit dans le CSV du banc (#81).

	struct FPerfCounters
	{
		double TickSec = 0.0;    // AHP_FaunaDirector::Tick entier (spawn queue + steering)
		double SteerSec = 0.0;   // SteerTick entier (collecte + boids + application)
		double BoidsSec = 0.0;   // les passes HP_FaunaSteering::Steer seules
		uint64 BoidsAgents = 0;  // agents pilotés, cumulés — coût/agent = BoidsSec/BoidsAgents

		/**
		 * `StepDirectMotion` seul, et le nombre de mobs déplacés. Leur rapport EST le coût réel
		 * d'un mob Visual par frame — celui que `VisualCostMs` est censé refléter. C'est ce qui
		 * permet à `/fauna budget auto` de recaler le budget sur la mesure au lieu d'un pari.
		 */
		double MotionSec = 0.0;
		uint64 MotionSteps = 0;

		// --- Ventilation du coût director (enquête dirtick, 2026-08-12) -------------------
		// Les deux premiers vivent DANS TickSec (le Tick les appelle), les trois suivants sur
		// TIMERS — donc HORS TickSec : la colonne dirtick du banc sous-estimait le director tant
		// qu'ils n'étaient pas comptés à part.

		double SpawnQueueSec = 0.0; // ProcessSpawnQueue (dans le Tick) — suspect n°1 : les spawns RATÉS ne consomment pas le budget
		double CorpseSec = 0.0;     // CorpseSweep (dans le Tick, throttlé 1 Hz)
		double WindowSec = 0.0;     // EvaluateWindows (timer 2 Hz)
		double SyncSec = 0.0;       // SyncInstancedTick (timer 1 Hz)
		double GrowthSec = 0.0;     // GrowthTick (timer 1 Hz)
	};

	/** Coût réel (ms) d'un mob Visual par frame, mesuré. 0 si rien n'a encore bougé en direct. */
	static float GetMeasuredVisualCostMs()
	{
		return PerfCounters.MotionSteps > 0
			? static_cast<float>(PerfCounters.MotionSec * 1000.0 / PerfCounters.MotionSteps)
			: 0.f;
	}

	/** Totaux cumulés depuis le dernier reset. Le banc échantillonne des DELTAS. */
	static const FPerfCounters& GetPerfCounters() { return PerfCounters; }

	static void ResetPerfCounters() { PerfCounters = FPerfCounters(); }

	// --- Le test décisif de #83 : la collision entre mobs -------------------
	//
	// HYPOTHÈSE À FALSIFIER (CSV du 2026-08-09) : le coût ne suit pas le NOMBRE de mobs mais leur
	// DENSITÉ — 503 mobs étalés coûtaient 90 ms/frame, 298 tassés sur l'anneau en coûtaient 142.
	// Signature d'un coût par CONTACT : chaque capsule balayée contre ses voisines à chaque frame
	// par le `CharacterMovementComponent`, en croissance quadratique avec la densité locale.
	//
	// Ce que fait le levier : les mobs cessent de se BOUSCULER (réponse `Ignore` au canal Pawn),
	// sans cesser d'être touchables — les traces de visée et les projectiles passent par d'autres
	// canaux. La séparation reste assurée par les boids, qui la calculent déjà.

	/** Coupe/rétablit la collision mob↔mob, immédiatement sur tous les acteurs vivants. */
	void SetNoInterMobCollision(bool bEnabled);

	bool IsNoInterMobCollision() const { return bNoInterMobCollision; }

	// --- LE MOUVEMENT DIRECT (#83) : appliquer la position au lieu de la demander
	//
	// MESURÉ sur trois sessions : un mob `Visual` en mouvement coûte 130-175 µs, quand le budget du
	// director le compte à 0,0035 — un facteur 38. Ni les boids (0,9 % de la seconde), ni les
	// tourelles (2 %), ni la collision inter-mobs (~0 à effectif égal), ni les cadavres (réglés par
	// `/fauna corpses`) n'expliquent l'écart. Il ne reste que l'APPLICATION du déplacement.
	//
	// Or les boids calculent déjà la position voulue. Passer par `AddMovementInput` fait tourner un
	// `CharacterMovementComponent` complet — balayages de collision, tests de sol, physique, modes
	// de mouvement — pour poser un point qu'on connaît. Le mouvement direct l'écrit lui-même :
	// intégration de la vitesse, `SetActorLocation` sans sweep, et une trace de sol à 1 Hz étalée
	// entre les mobs au lieu d'un test par frame.
	//
	// ⚠️ RÉSERVÉ À LA FORME `Visual`. Un mob `Vanilla` appartient à l'IA du jeu : lui retirer son
	// composant de mouvement casserait ses attaques et son pathfinding.

	/** Bascule le mouvement direct. À chaud, pour pouvoir mesurer l'écart dans la même session. */
	void SetDirectVisualMovement(bool bEnabled);

	bool IsDirectVisualMovement() const { return bDirectVisualMovement; }

	// --- L'animation des Visual : ce qu'on peut RACHETER avec la place libérée
	//
	// #70 concluait « le controller domine, pas l'animation » — mais cette mesure a été prise sur
	// des mobs IMMOBILES, exactement le protocole qui s'est révélé faux d'un facteur 38 pour le
	// mouvement (#83). La conclusion sur l'animation hérite donc du même doute : **à re-mesurer**.
	//
	// L'idée reste juste : purger les cadavres libère jusqu'à ~130 ms de frame (337 × 0,4 ms),
	// et une horde de mobs qui glissent sans bouger les pattes se voit. Ce levier permet de
	// dépenser la place gagnée là où elle s'entend, et de CHIFFRER ce qu'elle coûte.
	//
	// « Sans tout le reste » : l'animation seule revient. Ni controller, ni behavior tree, ni
	// CharacterMovementComponent, ni collision entre mobs — tout ce qui a été retiré le reste.

	/** Rend (ou retire) l'animation aux mobs `Visual`, immédiatement. */
	void SetVisualAnimation(bool bEnabled);

	bool IsVisualAnimation() const { return bVisualAnimation; }

	// --- Ce que le CSV du banc a besoin de mesurer (#81) --------------------

	/**
	 * Cadavres : créatures hostiles chargées et MORTES. Elles ne bougent plus mais restent des
	 * acteurs — collision, rendu, mémoire. Le premier CSV en a compté jusqu'à ~273 simultanés
	 * (`vivants − (vis+van) == kills`, à l'unité près), nettoyés seulement en toute fin de vague.
	 */
	int32 CountCorpses() const;

	/**
	 * Forme du troupeau vivant : effectif, rayon (cm) autour de son centre, et densité en
	 * mobs/100 m². C'est la densité, pas l'effectif, qui explique la frame — cette mesure existe
	 * pour le prouver ou l'infirmer au lieu de le déduire.
	 */
	void GetCrowdStats(int32& OutMovers, float& OutRadiusCm, float& OutDensityPer100m2) const;

	/**
	 * Durée de vie (s) d'un cadavre avant destruction par le mod. 0 = on laisse faire le jeu
	 * (comportement d'origine). Réglable à chaud par `/fauna corpses <s|off>`.
	 * Défaut 1 s : un cadavre coûte ~4x un mob vivant (ragdoll, mesuré #83) — les laisser
	 * s'accumuler est le premier poste de lag d'un siège.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Corpses")
	float CorpseLifetimeS = 1.f;

	/** Détruit tout de suite les cadavres hostiles chargés. Renvoie le nombre effacé. */
	int32 ClearCorpses();

	/** Distance (cm) joueur→groupe en deçà de laquelle un groupe s'instancie. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float InstantiateDistance = 25000.f;

	/**
	 * L'hystérésis SE JUGE AU GROUPE : on instancie à `InstantiateDistance`, on ne ré-absorbe qu'à
	 * `×HysteresisFactor`. Par mob, chacun clignoterait à son tour à la frontière.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float HysteresisFactor = 1.3f;

	/** Secondes hors fenêtre avant ré-absorption. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float DeinstantiateDelay = 10.f;

	/**
	 * Distance (cm) joueur→mob en deçà de laquelle un mob devient `Vanilla` : possédé par l'IA du
	 * jeu, il attaque et se déplace comme une créature normale. Les trois paliers (validés en jeu,
	 * 2026-08-07) : < 100 m = vanilla complet, 100–250 m = `Visual` en boids, au-delà = numérique.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float VanillaDistance = 10000.f;

	/**
	 * L'enveloppe, en millisecondes de frame estimées. UNE enveloppe et pas deux plafonds : elle
	 * dégrade proprement — une grosse horde proche consomme naturellement moins de combattants,
	 * sans règle d'arbitrage à écrire.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float FrameBudgetMs = 6.f;

	/** Poids (ms) d'un mob animé sans controller — le haut de la fourchette mesurée en #70. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float InstantiatedCostMs = 0.014f;

	/** Poids (ms) d'un mob vanilla complet, controller compris — mesuré en #70. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float VanillaCostMs = 0.232f;

	/**
	 * Poids (ms) d'un mob dessiné sans animation.
	 *
	 * ⚠️ 0,0035 était la mesure de #70 — sur des mobs IMMOBILES. En MOUVEMENT, trois sessions de
	 * banc (#81) donnent 130-175 µs : un facteur 38. Le budget garantit la frame ; un budget qui
	 * ment de 38× ne garantit rien, et c'est ce qui a laissé passer ~100 ms.
	 *
	 * La valeur ci-dessous est celle du mouvement DIRECT (`bDirectVisualMovement`), à re-mesurer
	 * au banc et à corriger ici — pas à deviner. Rendre le mouvement moins cher est le vrai
	 * chantier (#83) ; ce chiffre n'est que la sincérité en attendant.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	float VisualCostMs = 0.05f;

	/** Spawns par frame, jamais tout d'un coup : 1000 spawns dans une frame figent le jeu ~10 s (mesuré). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Window")
	int32 SpawnsPerFrame = 5;

	// --- Assauts (#74, étape 7) ------------------------------------------------
	// Le chemin UNIQUE d'une attaque : un groupe de rôle `Assault`. Le trajet hors champ, la
	// résolution abstraite et la fin d'assaut viennent d'AHP_WaveSubsystem (éprouvés en jeu) ;
	// la MATÉRIALISATION, elle, est déjà payée : c'est la fenêtre d'instanciation — un seul
	// mécanisme au lieu des trois seuils des vagues.

	/**
	 * Fait partir un assaut. Les mobs sont D'ABORD tirés du groupe résident du nid source (une
	 * attaque est une dépense réelle), complétés par des naissances si le nid n'a pas assez.
	 * Renvoie l'effectif parti, 0 si refusé (plafond).
	 */
	int32 LaunchAssault(FName SourceNestKey, const FVector& Origin, const FVector& TargetLocation, int32 Count);

	int32 GetAssaultGroupCount() const;

	/**
	 * Effectif DISPONIBLE du groupe résident d'un nid : ses records numériques. C'est ce qu'un
	 * assaut peut emporter — les mobs instanciés (sous les yeux du joueur) ne partent jamais.
	 */
	int32 GetAvailableResidentCount(FName NestKey) const;

	/** Dissout tous les assauts (`/wave kill`) : les acteurs sont ré-absorbés, les groupes supprimés. */
	int32 DisbandAssaults();

	/**
	 * Un nid vient d'être détruit : son groupe résident meurt avec lui — acteurs détruits, records
	 * perdus. Sans ça, le groupe (SAUVEGARDÉ) survivait au nid et continuait de matérialiser puis
	 * repeupler des mobs sur l'emplacement rasé — le bug « des mobs spawnent sans nid » du
	 * 2026-08-09. Appelé par `AHP_NestDirector::DestroyNest`, doublé d'un filet au GrowthTick pour
	 * les sauvegardes d'avant le correctif. Renvoie vrai si un groupe a été retiré.
	 */
	bool RemoveResidentGroup(FName NestKey);

	/** Lignes de `/wave list`. */
	TArray<FString> GetAssaultReport() const;

	/**
	 * Les créatures présentes dans un rayon, pour le radar (`Scanner/HP_ScannerRadar`).
	 *
	 * C'est le director qui répond, et pas le radar qui balaye le monde : la moitié de la faune
	 * n'existe pas en tant qu'acteurs (forme `Numeric`, #71) et resterait donc invisible à un
	 * `TActorIterator` — exactement la créature qu'on cherche, celle qui se terre hors de vue.
	 *
	 * `MaxContacts` borne le résultat : une horde de mille échos ne dirait rien de plus qu'une
	 * centaine, et coûterait mille fois plus cher à dessiner.
	 */
	void GetRadarContacts(const FVector& Origin, float RadiusCm,
		TArray<struct FHP_RadarContact>& OutContacts, int32 MaxContacts = 128) const;

	/**
	 * Une créature d'assaut vient de frapper un bâtiment. Sert UNIQUEMENT au bilan de la vague
	 * (bâtiments touchés / hors service) qu'affiche le HUD : les dégâts, eux, sont déjà appliqués
	 * par l'appelant.
	 *
	 * C'est le composant d'attaque qui appelle, parce que lui seul sait qu'un coup a porté ; il
	 * retrouve la vague par le `GroupKey` de l'étiquette `UHP_MobComponent` posée sur la créature.
	 * Un appel dont la clé ne désigne aucun assaut est ignoré sans bruit (créature rendue à l'IA
	 * vanilla, groupe résident, vague déjà résolue).
	 */
	void NotifyAssaultBuildingHit(FName GroupKey, AActor* Building, bool bBroke);

	void SetAssaultDebugDraw(bool bShow) { bAssaultDebugDraw = bShow; }

	bool IsAssaultDebugDrawEnabled() const { return bAssaultDebugDraw; }

	/** Calque x-ray (`/fauna xray`) : un mât magenta par groupe résident, dessiné À TRAVERS les murs. */
	void SetSpawnerXRay(bool bShow) { bSpawnerXRay = bShow; }

	bool IsSpawnerXRayEnabled() const { return bSpawnerXRay; }

	/** Vitesse de trajet hors champ (cm/s). LE curseur de difficulté : le temps de rentrer défendre. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AssaultSpeed = 300.f;

	/** Rayon (cm) d'arrivée sur la cible : « j'y suis », pas « j'en suis à 150 m ». */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AssaultArrivalRadius = 2000.f;

	/**
	 * Dégâts d'intégrité par créature et par seconde en résolution abstraite.
	 *
	 * Recalé le 2026-08-08 : 13,3 (le DPS théorique du siège) rasait une base en secondes — « boom,
	 * plus de base » vécu en jeu. À 2/s et 1500 PV par bâtiment, 6 mobs mettent ~2 min par machine :
	 * un assaut hors champ laisse le temps de RENTRER, c'est tout son intérêt.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AbstractDamagePerCreaturePerSecond = 2.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	int32 MaxActiveAssaults = 8;

	/**
	 * Nids qui partent ENSEMBLE dans une même vague.
	 *
	 * LE PROBLÈME QUE ÇA RÉPARE — l'orchestrateur ne laissait partir qu'UN nid, puis attendait la
	 * résolution complète avant d'en regarder un autre. Sur une carte où vingt nids plafonnent à
	 * 100 %, ça donne un filet continu de micro-assauts de 2 à 4 bestioles venant toujours d'un seul
	 * point : le joueur ne défend jamais une BASE, il tape un groupe à la fois, toujours du même
	 * côté. La cadence était réglable, la MASSE ne l'était pas.
	 *
	 * CE QUI CHANGE — la vague devient un SALVO : tous les nids prêts sont classés à l'opportunité,
	 * et les `MaxNestsPerWave` meilleurs partent dans le MÊME tick, chacun vers SA cible. La règle
	 * « une seule vague à la fois » ne bouge pas — c'est le CONTENU de la vague qui grossit. Et comme
	 * le cooldown ne repart qu'à la résolution du DERNIER groupe, monter ce nombre espace
	 * mécaniquement les vagues autant qu'il les grossit : moins souvent, plus gros.
	 *
	 * 1 rend exactement le comportement d'avant. Borné par `MaxActiveAssaults`, qui reste le plafond
	 * de sécurité (perf) de la carte entière.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	int32 MaxNestsPerWave = 4;

	/** Nids partis dans la dernière vague automatique (HUD, `/wave list`). */
	int32 GetLastWaveNestCount() const { return LastWaveNestCount; }

	/** Effectif total parti dans la dernière vague automatique, tous nids confondus. */
	int32 GetLastWaveMobCount() const { return LastWaveMobCount; }

	/**
	 * Fenêtre d'instanciation des groupes d'ASSAUT (cm) — bien plus large que les résidents : une
	 * attaque doit se VOIR venir (500 m), c'est toute la valeur du temps de trajet.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AssaultInstantiateDistance = 50000.f;

	/** Distance (cm) de passage en vanilla (combat) pour un mob d'assaut. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AssaultVanillaDistance = 5000.f;

	/**
	 * Indice de phase (0-based) à partir duquel les nids attaquent AUTOMATIQUEMENT. Repris tel quel
	 * du système de vagues (#51).
	 *
	 * ⚠️ CE VERROU EST LA PREMIÈRE CHOSE QUI FAIT CROIRE À UNE PANNE (vécu 2026-08-08 : 22 nids à
	 * 100 %, cooldown à 0, rien ne part). Il est parfaitement silencieux côté gameplay — seul le HUD
	 * le dit — et une partie de test se joue presque toujours en phase 1. `/nest gate 0` l'ouvre
	 * sans avoir à finir le Space Elevator ; `/nest attack` restait le seul chemin avant ça, et il
	 * ne teste PAS l'orchestrateur, seulement le nid.
	 *
	 * Réglage de session : ce n'est PAS un SaveGame, un rechargement rend le défaut. C'est voulu —
	 * un cheat qui se sauvegarde finit par mentir sur ce que le mod fait par défaut.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	int32 MinGamePhaseForAssaults = 1;

	/** Défaut de `MinGamePhaseForAssaults`, pour que `/nest gate on` sache où revenir. */
	static constexpr int32 DefaultMinGamePhaseForAssaults = 1;

	/**
	 * Le verrou de phase laisse-t-il passer les assauts MAINTENANT ? Sans phase lisible, il passe.
	 * Une seule vérité, lue par l'orchestrateur, par le HUD et par l'interrupteur du panneau — les
	 * trois divergeaient dès qu'on touchait au seuil.
	 */
	bool IsAssaultPhaseGateOpen() const;

	/**
	 * Secondes entre la FIN d'un assaut et le droit d'en lancer un autre — le « petit timer » qui
	 * évite l'enchaînement instantané. La cadence réelle vient des nids : sans un nid à 50 %+,
	 * rien ne part, cooldown écoulé ou pas.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Fauna|Assault")
	float AssaultCooldownSeconds = 90.f;

	/** Secondes avant la prochaine fenêtre de lancement automatique (0 = maintenant). Pour le HUD. */
	float GetAutoAssaultCooldownRemaining() const;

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

	/**
	 * Écrase les réglages ci-dessus avec ceux de la config du mod (menu Mods /
	 * FactoryGame/Configs/HostilePlanet.cfg).
	 *
	 * Appelée une seule fois, au BeginPlay. La config est la valeur de DÉPART, pas la vérité
	 * permanente : les commandes de chat continuent d'écrire directement dans les UPROPERTY, et
	 * ces overrides runtime ne sont pas persistés. Voir docs/plan_config_mod.md.
	 */
	void ApplyConfig();
protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

	/**
	 * Le tick ne tourne QUE quand le pilotage ou la fenêtre l'exigent (spawns étalés, boids à la
	 * frame). Le reste du director vit sur des timers — un subsystem qui tick pour rien est
	 * exactement ce que ce mod reproche aux controllers du jeu.
	 */
	virtual void Tick(float DeltaSeconds) override;

private:
	/** Compteurs de perf (voir GetPerfCounters). Écrits uniquement sur le game thread. */
	static FPerfCounters PerfCounters;

	/** Voir SetNoInterMobCollision. Honoré aussi par ApplyFormToActor, pour les mobs à venir. */
	bool bNoInterMobCollision = false;

	/** Pose (ou retire) l'ignorance du canal Pawn sur la capsule d'une créature. */
	void ApplyInterMobCollision(class AFGCreature* Creature) const;

	/** Voir SetDirectVisualMovement. */
	bool bDirectVisualMovement = true;

	/** Voir SetVisualAnimation. Défaut OFF : c'est le comportement mesuré de la v0.3. */
	bool bVisualAnimation = false;

	/**
	 * Ce qu'un mob piloté en direct a besoin de retenir d'une frame à l'autre. RUNTIME PUR : rien
	 * ici n'est `SaveGame` — un mob qui recharge repart de sa position, pas de son élan.
	 */
	struct FHP_VisualMotion
	{
		/** Vitesse réelle (cm/s). Sert aussi d'entrée d'alignement aux boids : sans composant de
		 *  mouvement, `AFGCreature::GetVelocity()` rend zéro et le troupeau perd sa cohésion. */
		FVector Velocity = FVector::ZeroVector;

		/** Altitude du sol sous le mob, rafraîchie à ~1 Hz. */
		float GroundZ = 0.f;
		bool bGroundValid = false;
		float NextGroundTraceAt = 0.f;
	};

	TMap<uint64, FHP_VisualMotion> VisualMotion;

	/** Allume/éteint le composant de mouvement d'une créature selon sa forme et le réglage. */
	void ApplyMovementComponentForForm(class AFGCreature* Creature, EHP_MobForm Form) const;

	/** Intègre la vitesse voulue et pose la position. Renvoie la vitesse retenue (pour les boids). */
	FVector StepDirectMotion(class AFGCreature* Creature, uint64 MobId,
		const FVector& DesiredVelocity, float DeltaSeconds);

	/** Balayage 1 Hz : détruit les cadavres plus vieux que CorpseLifetimeS. Ne fait rien si 0. */
	void CorpseSweep();

	/** Premier instant où chaque cadavre a été VU mort — le jeu ne l'expose pas. */
	TMap<FObjectKey, float> CorpseSeenAt;

	float NextCorpseSweepAt = 0.f;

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

	// --- Peuplement numérique (#72) -------------------------------------------

	/**
	 * Crée le groupe résident de ce spawner s'il n'existe pas encore. Appelé depuis `TrackSpawner`,
	 * donc au fil des balayages et des délégués : le peuplement suit le world partition, comme la
	 * promotion des nids — une passe unique au démarrage ne verrait qu'une poignée de spawners.
	 */
	void EnsureGroupForSpawner(AFGCreatureSpawner* Spawner);

	/**
	 * Fait vivre les groupes : les résidents sous leur effectif cible gagnent un record toutes les
	 * `GroupBirthInterval` secondes. Tous les groupes à chaque tick de 1 s — PAS de tourniquet,
	 * contrairement aux nids : ici c'est deux additions par groupe, pas un échantillonnage de
	 * menace, et 500 groupes à 1 Hz ne se mesurent pas.
	 */
	void GrowthTick();

	/** Fabrique un record : id du compteur global, offset tiré dans le disque de formation. */
	FHP_MobRecord MakeMobRecord(uint8 SpeciesIndex);

	/**
	 * L'ancre est-elle dans un secteur bâti (sa cellule de menace ou une voisine contient des
	 * bâtiments du joueur) ? C'est la règle vanilla « pas de respawn près d'une base », que les
	 * groupes résidents doivent respecter — voir EvaluateWindows (2026-08-09).
	 */
	bool IsAnchorNearBase(const FVector& Anchor) const;

	/** Voir SetSpawnerXRay. Runtime pur, éteint par défaut : c'est un outil d'inspection. */
	bool bSpawnerXRay = false;

	/** Dessine le calque x-ray (1 Hz, depuis GrowthTick). */
	void DrawSpawnerXRay() const;

	/**
	 * Les groupes, indexés par clé stable (celle du nid). TMap en jeu pour la recherche, TArray
	 * aplati dans la sauvegarde — même patron que `AHP_NestDirector::NestStates`.
	 */
	TMap<FName, FHP_CreatureGroup> Groups;

	UPROPERTY(SaveGame)
	TArray<FHP_CreatureGroup> SavedGroups;

	/** Compteur d'identité des mobs. Sauvegardé : deux mobs ne partagent JAMAIS un id, même entre sessions. */
	UPROPERTY(SaveGame)
	uint64 NextMobId = 1;

	/** Compteur de clés d'assaut ("assault_<n>"). Sauvegardé : une clé ne se réutilise jamais. */
	UPROPERTY(SaveGame)
	uint64 NextAssaultId = 1;

	/**
	 * Fait vivre les assauts (1 Hz, depuis le timer de vie numérique) : trajet hors champ,
	 * position suivant les acteurs quand le groupe est matérialisé, résolution abstraite à
	 * l'arrivée sans témoin, fin d'assaut.
	 */
	void AssaultTick(float DeltaSeconds);

	/** Bâtiment que la résolution abstraite doit taper dans cette cellule (priorité du siège, #47). */
	AActor* FindAbstractTarget(const FIntPoint& Cell, int32& OutCandidates) const;

	/**
	 * Calcule le corridor d'approche d'un assaut : UN appel navmesh du point d'entrée (posé au
	 * sol) vers la cible, corridor terrain en secours quand la navmesh n'existe pas encore là.
	 * Voir l'implémentation pour la contrainte des invokers. Renvoie faux si rien n'est calculable
	 * (sol pas chargé) — l'appelant retentera.
	 */
	bool ComputeApproachPath(FHP_CreatureGroup& Group);

	/**
	 * Colle le groupe sur le premier point de son corridor — mais SEULEMENT si c'est à côté. Un
	 * recalage lointain est une téléportation : voir l'implémentation.
	 */
	void SnapGroupToPathStart(FHP_CreatureGroup& Group) const;

	/**
	 * LA navmesh d'une espèce — pas « la » navmesh. Le jeu en déclare six, une par agent ; toute
	 * requête sans agent tape dans « Default » et ne dit rien d'une araignée. Voir l'implémentation.
	 */
	class ANavigationData* GetNavDataForSpecies(uint8 SpeciesIndex, const FVector& Near,
		FName* OutAgentName = nullptr) const;

	/** Le spawner d'un nid, retrouvé depuis sa clé stable. Null si le nid n'est pas chargé. */
	class AFGCreatureSpawner* FindSpawnerForNestKey(FName NestKey) const;

	/** Fait du nid source un invoker navmesh le temps de son assaut : sans tuiles, pas de chemin. */
	void SetAssaultInvoker(FName AssaultKey, FName SourceNestKey);

	/** Rend les invokers des assauts qui n'existent plus. Balayage, pas libération par appelant. */
	void SweepAssaultInvokers();

	/** Nid source → invoker allumé, par assaut vivant. Runtime pur : rien à sauvegarder. */
	TMap<FName, TWeakObjectPtr<class AFGCreatureSpawner>> AssaultInvokers;

	/** Consomme les waypoints passés (2D, rayon large) — `Group.Position` doit être à jour. */
	void AdvanceApproachWaypoint(FHP_CreatureGroup& Group) const;

	/** Cible instantanée du trajet et des boids : waypoint courant du corridor, sinon la destination. */
	FVector GetApproachTarget(const FHP_CreatureGroup& Group) const;

	/**
	 * Calque debug des assauts (`/wave debug on`) : mât cyan = la wave, mât rouge = sa cible,
	 * chemin vert (navmesh) / orange (filet terrain), piquets jaunes = waypoints.
	 */
	void DrawApproachDebug(const FHP_CreatureGroup& Group) const;

	/** Recompose les cartes du HUD des vagues (phase, effectif, avancement, bilan) — 1 Hz. */
	void UpdateWaveBanner();

	/** Range l'issue d'une vague qui vient de se résoudre, pour que le HUD puisse l'animer. */
	void RecordWaveOutcome(const FHP_CreatureGroup& Group, bool bWon);

	/**
	 * L'ORCHESTRATEUR UNIQUE des attaques (décision 2026-08-08). L'ancien monde avait DEUX
	 * chefs — l'arbitre des nids (fenêtre de 180 s, aveugle à la vie réelle des groupes) et le
	 * director — et le premier ne savait jamais qu'un assaut était FINI : après la première vague,
	 * plus rien ne partait. Désormais : pas de vague en cours + cooldown écoulé + des nids à
	 * `AttackThreshold`+ avec une cible → les `MaxNestsPerWave` mieux placés (opportunité) partent
	 * ENSEMBLE. Le NestDirector n'est plus qu'un registre bas niveau des nids (promotion, mémoire,
	 * soulagement, factions).
	 */
	void AutoAssaultTick();

	/** La fin d'un assaut (anéanti, terminé, dissous) arme le cooldown avant le suivant. */
	void ScheduleAssaultCooldown();

	float NextAutoAssaultTime = 0.f;

	/** Composition de la dernière vague partie. Runtime pur : c'est de l'observabilité, pas un état. */
	int32 LastWaveNestCount = 0;
	int32 LastWaveMobCount = 0;

	/** Message système dans le chat du joueur local (alerte d'attaque). */
	void BroadcastAlert(const FString& Line);

	/**
	 * Un VRAI ping du jeu (boussole + effet monde, 10 s) à cet endroit — celui du clic-molette,
	 * spawné par le PlayerController avec sa classe d'acteur d'origine. Soumis au même anti-spam
	 * par cellule que l'alerte : c'est l'appelant qui décide quand pinger.
	 */
	void PingLocation(const FVector& Location);

	/**
	 * Dernière alerte par CELLULE attaquée — le patron anti-spam d'Age of Empires : une alerte ne
	 * repart pas tant qu'une autre est active dans la même zone (ici : même cellule, 30 s).
	 */
	TMap<FIntPoint, float> LastCellAlertTime;

	/**
	 * Vagues résolues encore à l'écran (victoire/défaite + bilan). Purgées par `UpdateWaveBanner`
	 * passé `FHP_WaveBanner::OutcomeHoldSeconds`.
	 */
	TArray<FHP_WaveOutcome> RecentOutcomes;

	/**
	 * Lignes de la section HUD `"waves"` (celle que le WaveSubsystem enregistrait — la clé survit
	 * pour que le panel F7 et `/hud` retrouvent leur onglet). Recalculées à 1 Hz, servies à chaque
	 * frame : le fournisseur Slate ne recompte jamais rien.
	 */
	TArray<FString> AssaultHudCache;

	bool bAssaultDebugDraw = false;

	/**
	 * La table d'espèces : `SpeciesIndex` d'un record est un index DANS CE TABLEAU.
	 *
	 * ⚠️ L'ORDRE EST UNE IDENTITÉ SAUVEGARDÉE : ne jamais réordonner ni insérer — on AJOUTE EN FIN,
	 * sinon toutes les sauvegardes existantes changent d'espèces en silence.
	 *
	 * ⚠️ DES CHEMINS SOUPLES, PAS DES `FClassFinder`, et c'est un écart assumé au plan : un
	 * `FClassFinder` raté est FATAL au chargement, et résoudre 18 classes de créatures dans le
	 * constructeur chargerait leurs meshes et anim BP alors que la phase numérique n'instancie
	 * rien. L'instanciation (#73) fera le `LoadSynchronous` à la première promotion — légal hors
	 * constructeur, contrairement à `ConstructorHelpers`.
	 */
	TArray<TSoftClassPtr<AFGCreature>> SpeciesTable;

	/** Résolutions déjà faites (classe → index) : le balayage repasse sur les mêmes classes en boucle. */
	TMap<FName, uint8> SpeciesIndexCache;

	/** Classes de spawner jamais trouvées dans la table (repli sur 0). Dit dans `/fauna list`. */
	int32 UnknownSpeciesCount = 0;

	/**
	 * Phase vue au dernier GrowthTick, -2 = jamais. Au changement (et au premier tick d'une
	 * session), les cibles des groupes résidents sont RE-TIRÉES de l'intervalle de la phase — sans
	 * ça, un retuning de `PopulationByPhase` ne toucherait jamais une sauvegarde existante.
	 */
	int32 LastPhaseSeen = -2;

	FTimerHandle GrowthTimerHandle;

	// --- Fenêtre & formes (#73, #76) ------------------------------------------

	/** Un spawn décidé mais pas encore fait : la file est ce qui étale la charge. */
	struct FPendingSpawn
	{
		FName GroupKey;
		uint64 MobId = 0;
		EHP_MobForm Form = EHP_MobForm::Visual;
	};

	/**
	 * Juge la fenêtre de chaque groupe (2 Hz) : promotions sous budget, hystérésis, ré-absorption
	 * après délai, et bascules Visual <-> Instantiated des acteurs vivants.
	 */
	void EvaluateWindows();

	/** Dépile au plus `SpawnsPerFrame` spawns. Appelé du Tick. */
	void ProcessSpawnQueue();

	/** Une passe de boids par groupe + la volée de test. Appelé du Tick. */
	void SteerTick(float DeltaSeconds);

	/**
	 * 1 Hz : PV et offset de chaque mob instancié recopiés dans son record — « au fil de l'eau »,
	 * pour que la ré-absorption n'ait RIEN à photographier. Re-désarme aussi le timer d'orphelin
	 * (ceinture : on l'a déjà fait au spawn, mais son réarmement par le jeu n'est pas observé).
	 */
	void SyncInstancedTick();

	/** Fait naître l'acteur d'un record. Renvoie nullptr si le sol ou la classe manquent. */
	AFGCreature* SpawnMobActor(FHP_CreatureGroup& Group, FHP_MobRecord& Record, EHP_MobForm Form);

	/**
	 * Applique une forme à un acteur vivant. Le GROUPE décide du cerveau de la forme Vanilla :
	 * un résident est possédé par l'IA du jeu (aggro joueur), un ASSAILLANT reçoit le composant
	 * de siège — il attaque les bâtiments, pas le joueur.
	 */
	void ApplyFormToActor(const FHP_CreatureGroup& Group, AFGCreature* Creature, EHP_MobForm Form);

	/** Ré-absorbe UN mob : offset recalculé, acteur détruit, record en `Numeric`. */
	void ReabsorbMob(FHP_CreatureGroup& Group, FHP_MobRecord& Record, AFGCreature* Creature);

	/** Retrouve groupe + record depuis un acteur (via son UHP_MobComponent). nullptr si étranger. */
	bool FindMobByActor(AActor* Actor, FHP_CreatureGroup*& OutGroup, FHP_MobRecord*& OutRecord);

	/** Positions des pawns de tous les joueurs. Vide = personne, donc aucune fenêtre. */
	void GetPlayerPositions(TArray<FVector>& OutPositions) const;

	UFUNCTION()
	void OnInstancedMobDied(AActor* DeadActor);

	UFUNCTION()
	void OnInstancedMobDestroyed(AActor* DestroyedActor);

	/** Détache délégués et registre d'un acteur qu'on s'apprête à détruire ou à oublier. */
	void ForgetInstancedActor(AFGCreature* Creature, uint64 MobId);

	/** Interrupteur du système fenêtre. Runtime pur, pas sauvegardé : se rallume à la main. */
	bool bWindowEnabled = false;

	/**
	 * L'état du maître, sauvegardé. VRAI par défaut depuis le 2026-08-08 : le mod est en
	 * développement actif, il s'active seul sur une partie neuve — `/hp off` reste la sortie,
	 * et le choix survit au rechargement dans les deux sens.
	 */
	UPROPERTY(SaveGame)
	bool bMasterEnabled = true;

	/** Applique (ou retire) les quatre leviers du maître, sans toucher au drapeau sauvegardé. */
	void ApplyMasterLevers(bool bEnabled);

	FTimerHandle MasterArmTimerHandle;

	// --- Télémétrie (2026-08-07) : « steer ne fait rien » et « pas de respawn » partagent le même
	// organe (le Tick). Ces compteurs existent pour que le LOG désigne le maillon cassé au lieu de
	// nous laisser deviner — même philosophie que /fauna diag.

	uint64 TickCount = 0;

	float LastTickTime = -1.f;

	/** Armé par SetSteerTest : le premier SteerTick loggue l'état complet d'une créature pilotée. */
	bool bSteerDiagPending = false;

	int32 SpawnedTotal = 0;
	int32 SpawnFailNoGround = 0;
	int32 SpawnFailClass = 0;
	int32 ReabsorbedTotal = 0;

	/** Les acteurs vivants du director, par id de mob. Weak : le registre n'empêche rien de mourir. */
	TMap<uint64, TWeakObjectPtr<AFGCreature>> InstancedMobs;

	/**
	 * PV max observés par index d'espèce (#110). Runtime pur, PAS sauvegardé : c'est un cache de ce
	 * que le jeu nous a montré, pas une donnée de partie. Une partie rechargée réapprend au premier
	 * mob instancié, et retombe sur `NumericFallbackMaxHealth` en attendant.
	 */
	TMap<uint8, float> SpeciesMaxHealth;

	/** Compteur de diagnostic : mobs numériques tués par la défense. */
	int32 NumericKills = 0;

	TArray<FPendingSpawn> PendingSpawns;

	/** Ids déjà en file — l'évaluation repasse toutes les 0,5 s, sans ça elle empilerait des doublons. */
	TSet<uint64> PendingIds;

	int32 ExternallyDestroyedCount = 0;

	FTimerHandle WindowTimerHandle;
	FTimerHandle SyncTimerHandle;

	// --- Pilotage de test (étape 3) -------------------------------------------

	bool bSteerTestActive = false;

	FVector SteerTestDestination = FVector::ZeroVector;

	/** Les créatures `bench ... noai`, enrôlées à leur naissance. Weak, purgées au fil des passes. */
	TArray<TWeakObjectPtr<AFGCreature>> SteerTestCreatures;

	/** (Dés)arme le tick d'acteur selon ce qui tourne (fenêtre, test de pilotage). */
	void UpdateTickEnabled();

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
