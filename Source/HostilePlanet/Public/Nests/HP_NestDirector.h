#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "Nests/HP_NestComponent.h" // EHP_NestFaction, membre de la sauvegarde
#include "HP_NestDirector.generated.h"

/**
 * Le calme qui suit la destruction d'un nid (#37).
 *
 * POURQUOI CE N'EST PAS UNE BAISSE DE MENACE — la menace est produite par le JOUEUR (empreinte de
 * ses bâtiments, #17) ; y toucher voudrait dire « détruire un nid démonte une partie de l'usine ».
 * Ce qui doit baisser, c'est la pression SUBIE : les nids voisins encaissent la perte et mettent
 * du temps à réapprendre à monter en force. Le soulagement est donc un facteur appliqué à
 * l'ACCUMULATION, dans la région, et il se résorbe.
 *
 * Il se résorbe parce qu'un soulagement définitif éteindrait le mod : un joueur méthodique
 * nettoierait la carte une fois et n'aurait plus jamais d'attaque. « Durable » veut dire qu'on ne
 * le récupère pas en deux minutes, pas que c'est acquis pour toujours.
 */
USTRUCT()
struct FHP_NestRelief
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FVector Location = FVector::ZeroVector;

	UPROPERTY(SaveGame)
	float Radius = 0.f;

	/**
	 * Secondes restantes — et non une date de fin. `GetTimeSeconds()` repart de zéro à chaque
	 * chargement : une date absolue sauvegardée serait dans le passé au reload, et tous les
	 * soulagements s'évaporeraient en rechargeant la partie.
	 */
	UPROPERTY(SaveGame)
	float Remaining = 0.f;

	/** Durée d'origine, gardée pour connaître l'avancement de la résorption. */
	UPROPERTY(SaveGame)
	float Duration = 1.f;

	/** Facteur d'accumulation retiré au plus fort du soulagement (1 = arrêt total). */
	UPROPERTY(SaveGame)
	float Strength = 1.f;
};

/**
 * Ce que la faction d'un biome retient des nids qu'on lui a pris (#37).
 *
 * L'ENVERS DU SOULAGEMENT, et à une autre échelle. Détruire un nid calme l'ENDROIT — mais le
 * biome, lui, encaisse une perte, et ses nids restants montent en force plus vite. La faction se
 * rebelle : on ne grignote pas un territoire impunément.
 *
 * Les deux ne se contredisent pas parce qu'ils ne parlent pas de la même chose. Le soulagement est
 * un cercle sur la carte : il rend un secteur habitable, ce qui reste la récompense du nettoyage.
 * La rancune est une propriété de la FACTION, sans géographie : elle dit que le travail commencé
 * doit être fini. Un joueur qui détruit trois nids sur dix dans le marais a une clairière tranquille
 * et sept nids qui chargent deux fois plus vite.
 *
 * Elle ne s'oublie pas avec le temps — c'est une dette, pas une humeur. Elle disparaît quand il ne
 * reste plus un nid de la faction pour la porter : le biome est alors pacifié pour de bon.
 */
USTRUCT()
struct FHP_FactionGrievance
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	EHP_NestFaction Faction = EHP_NestFaction::Neutral;

	/** Nids de cette faction détruits depuis le début de la partie. */
	UPROPERTY(SaveGame)
	int32 NestsLost = 0;
};

/**
 * Ce qu'un nid laisse derrière lui quand son composant disparaît — et ce qu'il retrouve en
 * revenant. Indexé par une clé stable (voir `AHP_NestDirector::MakeNestKey`), pas par un pointeur :
 * l'acteur porteur n'existe plus au moment où l'on relit.
 */
USTRUCT()
struct FHP_NestSaveData
{
	GENERATED_BODY()

	UPROPERTY(SaveGame)
	FName NestKey;

	UPROPERTY(SaveGame)
	float Strength = 0.f;

	UPROPERTY(SaveGame)
	EHP_NestFaction Faction = EHP_NestFaction::Neutral;

	UPROPERTY(SaveGame)
	int32 AssaultCount = 0;

	/** Nid détruit par le joueur : il ne doit plus jamais être re-promu (#37). */
	UPROPERTY(SaveGame)
	bool bDestroyed = false;
};

/** Trace d'un assaut lancé, pour plafonner les attaques concurrentes. */
USTRUCT()
struct FHP_ActiveAssault
{
	GENERATED_BODY()

	UPROPERTY()
	TWeakObjectPtr<UHP_NestComponent> Nest;

	/** Temps monde du lancement. L'assaut est considéré terminé après AssaultWindow. */
	UPROPERTY()
	float StartTime = 0.f;

	UPROPERTY()
	int32 CreaturesSent = 0;
};

/**
 * Arbitre global des attaques de nids.
 *
 * LE PROBLÈME — chaque nid décidait seul (#33). Avec un seul nid c'est parfait ; avec cinq nids
 * chargés, ils franchissent leur seuil dans la même minute et le joueur se prend cinq assauts
 * simultanés. Pas parce que le jeu a décidé d'être dur : parce que personne ne regarde l'ensemble.
 *
 * CE QUI CHANGE — la décision REMONTE du nid vers le director. Les nids accumulent et
 * mûrissent ; c'est le director qui, à son rythme, regarde qui est prêt et laisse partir au plus
 * un assaut à la fois. Un nid ne perd rien à attendre : sa force reste, il partira au tour
 * suivant. Le rythme du jeu devient donc réglable en un seul endroit, au lieu d'émerger de la
 * somme de N nids qui s'ignorent.
 *
 * PRIORITÉ AU PLUS CHARGÉ, et pas au premier prêt : c'est ce qui fait que l'attaque qui part est
 * celle qui a le plus de sens — le nid que le joueur a le plus nourri. Un ordre d'arrivée
 * dépendrait de l'ordre des acteurs dans le monde, c'est-à-dire de rien.
 *
 * C'est aussi le point d'entrée naturel du pilotage par PHASE (v0.3) : « phase 2 = un assaut
 * léger toutes les dix minutes » se règlera ici, pas dans chaque nid.
 */
UCLASS()
class HOSTILEPLANET_API AHP_NestDirector : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	static AHP_NestDirector* Get(const UObject* WorldContext);

	// Begin IFGSaveInterface
	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override;
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }
	// End IFGSaveInterface

	// --- Mémoire des nids (#38) ----------------------------------------------
	// LE PROBLÈME N'EST PAS QUE LA SAUVEGARDE. Un UHP_NestComponent est attaché EN CODE à un
	// acteur du jeu : il n'est donc jamais sérialisé, et surtout il MEURT AVEC SA CELLULE. Le
	// world partition décharge la zone dès que le joueur s'éloigne — sans mémoire externe, un nid
	// perd sa jauge chaque fois qu'on lui tourne le dos, ce qui rend l'accumulation (#32)
	// strictement inutile hors de la zone où l'on se trouve.
	//
	// Le director tient donc l'état, indexé par une clé stable, et le nid n'est plus qu'un
	// affichage temporaire de cet état : il le lit en arrivant, le rend en partant.

	/**
	 * Identité stable d'un nid, indépendante de sa présence en mémoire.
	 *
	 * C'est le chemin d'objet de l'acteur porteur. Pour un spawner de la carte, ce chemin est
	 * figé dans le package du niveau (world partition : un fichier par acteur, nom `..._UAID_...`)
	 * et il est le même d'une partie à l'autre. La position aurait aussi fait l'affaire — les
	 * spawners ne bougent pas — mais elle confondrait deux nids empilés et donnerait une clé qui
	 * ne veut plus rien dire dans un log.
	 */
	static FName MakeNestKey(const AActor* Owner);

	/** Rend au nid l'état laissé par son prédécesseur. Sans entrée connue, ne touche à rien. */
	void RestoreNestState(UHP_NestComponent* Nest);

	/** Recueille l'état d'un nid qui s'en va (déchargement de cellule, ou sauvegarde). */
	void RememberNestState(const UHP_NestComponent* Nest);

	/** Ce spawner a-t-il déjà été détruit en tant que nid ? (empêche la re-promotion, #37) */
	bool IsNestDestroyed(FName NestKey) const;

	/** Nids connus, chargés ou non. Le seul moyen de VOIR que la mémoire fait son travail. */
	int32 GetRememberedNestCount() const { return NestStates.Num(); }

	// --- Destruction d'un nid (#37) ------------------------------------------

	/**
	 * Détruit un nid : il ne reviendra pas, et la région respire.
	 *
	 * Le SPAWNER vanilla, lui, n'est pas supprimé — c'est un acteur du niveau que le world
	 * partition rechargera quoi qu'on fasse. On lui retire ce qui en faisait un nid (le composant)
	 * et on note l'endroit comme mort. La faune du jeu, elle, continue d'exister : ce qui meurt
	 * ici, c'est la capacité de cet endroit à ORGANISER des assauts, pas la vie sauvage.
	 */
	void DestroyNest(UHP_NestComponent* Nest);

	/** Soulagement local : 1 = normal, 0 = plus rien ne monte ici. */
	float GetReliefMultiplierAt(const FVector& Location) const;

	/** Rancune de faction : 1 = normal, au-delà les nids de ce biome montent plus vite. */
	float GetGrievanceMultiplier(EHP_NestFaction Faction) const;

	/** Nids perdus par cette faction (HUD, cheats). */
	int32 GetNestsLost(EHP_NestFaction Faction) const;

	/** Rancune posée à la main, pour tester les seuils sans détruire dix nids (`/nest grudge`). */
	void SetNestsLost(EHP_NestFaction Faction, int32 Count);

	/** Gain d'accumulation par nid perdu, en fraction (0.25 = +25 % par nid). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Relief")
	float GrievancePerNestLost = 0.25f;

	/** Plafond de la rancune (2 = accumulation triplée au pire). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Relief")
	float MaxGrievance = 2.f;

	// --- Faction des nids promus (#31) ---------------------------------------

	/**
	 * Nom du biome à cet endroit, vide s'il n'y en a pas.
	 *
	 * LE JEU CONNAÎT SES BIOMES. Ce ne sont pas des zones de gameplay mais des volumes
	 * d'ATMOSPHÈRE (`AFGAtmosphereVolume` → `UFGBiome`) : ce sont eux qui donnent au marais son
	 * brouillard et au désert sa lumière. Coffee Stain les a posés sur toute la carte
	 * (Biome_Atmosphere_Swamp, Biome_RockyDesert_Main_01, Biome_Atmosphere_Cave_Main…), et ils
	 * sont lisibles en jeu. On n'a donc ni coordonnées à inventer, ni zones à redessiner :
	 * la géographie du jeu répond elle-même à la question « où suis-je ? ».
	 */
	FString GetBiomeNameAt(const FVector& Location);

	/**
	 * Faction d'un nid : le BIOME d'abord, l'ESPÈCE en repli.
	 *
	 * Le biome est la bonne réponse quand il est là — c'est l'endroit qui fait la faction, pas la
	 * bestiole. Mais toute la carte n'est pas couverte, et un nid sans volume d'atmosphère aurait
	 * une faction neutre par accident. L'espèce du spawner est alors une approximation honnête :
	 * les hogs ne vivent pas là où vivent les stingers.
	 */
	EHP_NestFaction ResolveFaction(const FVector& Location, const TSubclassOf<AFGCreature>& CreatureClass);

	/** Soulagements encore actifs (HUD, `/nest list`). */
	int32 GetActiveReliefCount() const { return Reliefs.Num(); }

	/** Durée (s) du soulagement laissé par un nid détruit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Relief")
	float ReliefDuration = 1800.f;

	/** Part de l'accumulation retirée juste après la destruction (1 = arrêt total). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Relief")
	float ReliefStrength = 1.f;

	/** Rayon du soulagement, en multiple du territoire du nid détruit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Relief")
	float ReliefRadiusScale = 1.5f;

	/** Nombre maximum d'assauts considérés « en cours » simultanément. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	int32 MaxConcurrentAssaults = 1;

	/** Délai minimum (s) entre deux lancements, même si le plafond n'est pas atteint. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	float MinDelayBetweenAssaults = 90.f;

	/** Durée (s) au bout de laquelle un assaut cesse d'être compté comme en cours. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	float AssaultWindow = 180.f;

	/** Période d'arbitrage (s). Inutile d'y regarder plus souvent : les jauges bougent lentement. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	float ArbitrateInterval = 5.f;

	/** Arbitrage actif ? Coupé, les nids ne partent plus qu'à la main (`/nest attack`). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	bool bEnabled = true;

	/**
	 * Débit du tourniquet d'accumulation, en nids par seconde. Même raison d'être que
	 * `CellsPerSecond` côté grille : à plusieurs centaines de nids, un timer chacun ferait des
	 * centaines de réveils par seconde pour avancer des jauges qui bougent de 0,02 par seconde.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	float NestsPerSecond = 20.f;

	/** Promouvoir automatiquement les spawners hostiles de la carte en nids ? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Director")
	bool bPromoteWorldSpawners = true;

	// --- Renforcement des spawners de la carte -------------------------------
	// Coffee Stain pose un ou deux hogs sur un gisement : de quoi signaler « attention » sans
	// jamais interdire l'accès. Or ici une ressource gardée doit se MÉRITER — poser un mineur en
	// zone hostile, c'est prendre le lieu à quelqu'un. Deux bestioles ne racontent pas ça.
	//
	// On modifie le spawner DU JEU plutôt que d'ajouter les nôtres à côté : lui seul sait faire
	// apparaître et disparaître ses créatures avec la distance et les faire revenir après N jours.
	// Doubler ce travail donnerait deux populations qui s'ignorent au même endroit.

	/** Renforcer la population des spawners promus ? */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Population")
	bool bReinforceSpawners = true;

	/**
	 * Population visée par spawner, UNE ENTRÉE PAR PHASE du Space Elevator.
	 *
	 * LA PHASE MESURE L'ÉQUIPEMENT DU JOUEUR, et c'est pour ça qu'elle sert d'échelle. Un joueur
	 * qui monte dans les tiers a des armes, de l'énergie, des murs : la carte peut se durcir sans
	 * devenir injuste. Et celui qui traîne en phase 1 n'est jamais puni de jouer lentement — ce
	 * qu'une échelle par temps écoulé ou par taille de base ferait inévitablement.
	 *
	 * On LIT la phase, on ne l'écrit jamais : `SetGamePhaseFromGamePhaseIndex()` ferait réellement
	 * avancer le Space Elevator du joueur, déblocages et messages narratifs compris.
	 *
	 * Au-delà de la dernière entrée, c'est la dernière qui s'applique — le tableau n'a donc pas
	 * besoin de suivre le jeu s'il ajoute une phase.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Population")
	TArray<FInt32Interval> PopulationByPhase = {
		// Retuning du 2026-08-08 (15 min de jeu) : l'early débordait — retour au gabarit vanilla
		// (2-4 par nid), la montée vient avec les phases.
		FInt32Interval(2, 4),    // phase 1 — le joueur a un fusil à clous et trois plaques
		FInt32Interval(3, 6),    // phase 2
		FInt32Interval(5, 9),    // phase 3
		FInt32Interval(8, 14),   // phase 4
		FInt32Interval(12, 20)   // phase 5 et au-delà
	};

	/** Population visée à la phase courante. */
	FInt32Interval GetTargetPopulation() const;

	/**
	 * PV du corps frappable d'un nid, PAR PHASE — même logique d'échelle que la population : le
	 * joueur mieux armé mérite des nids plus coriaces. Calibré sur la mesure du Zapper (5 dégâts
	 * le coup, observé 2026-08-07) : phase 1 = 50 PV = 10 coups. 100 PV étaient « trop longs ».
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Population")
	TArray<float> NestBodyHealthByPhase = { 50.f, 75.f, 100.f, 150.f, 200.f };

	/** PV du corps de nid à la phase courante (dernière entrée au-delà du tableau). */
	float GetNestBodyHealth() const;

	/** Indice de phase du jeu (0 = première), -1 si le gestionnaire est introuvable. */
	int32 GetGamePhaseIndex() const;

	/**
	 * Porte la population d'un spawner à l'intervalle voulu. False s'il n'y avait rien à faire.
	 *
	 * ⚠️ `mNumberOfCreatures` est PROTECTED sur `AFGCreatureSpawner`, et un spawner est un acteur
	 * du NIVEAU : on ne peut ni le sous-classer ni en hériter, les deux échappatoires habituelles.
	 * On passe donc par le système de propriétés d'Unreal, qui adresse la mémoire par le nom de
	 * l'UPROPERTY et ignore la notion d'accès C++. Même mur que `mRecipes` sur les recettes.
	 */
	bool ReinforceSpawner(class AFGCreatureSpawner* Spawner);

	/** Spawners renforcés depuis le début de la partie (observabilité). */
	int32 GetReinforcedCount() const { return ReinforcedCount; }


	/** Secondes restantes avant qu'un nouvel assaut soit autorisé (0 = tout de suite). */
	float GetCooldownRemaining() const;

	/** Assauts encore comptés comme en cours. */
	int32 GetActiveAssaultCount() const;

	/** Un assaut vient de partir hors arbitrage (cheat) : on l'enregistre quand même. */
	void NotifyAssaultLaunched(UHP_NestComponent* Nest, int32 CreaturesSent);

	// --- Calque de debug des nids (`/nest debug show`) -----------------------
	// Hébergé ici parce que le director est le seul acteur du système de nids qui ait un monde et
	// un timer. Les nids eux-mêmes ne peuvent pas porter ce calque : il doit aussi montrer les
	// spawners VANILLA, qui n'appartiennent pas au mod.

	/** Affiche/masque le calque : boîte + mât vertical sur chaque nid et spawner à portée. */
	void SetNestDebugDraw(bool bShow);

	bool IsNestDebugDrawEnabled() const { return bNestDebugDraw; }

	/** Rayon d'affichage (cm). Au-delà, on ne dessine pas : il y a des centaines de spawners. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Debug")
	float DebugDrawRange = 30000.f;

	/** Hauteur (cm) du mât vertical — ce qui rend un nid repérable de loin, à travers le relief. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Debug")
	float DebugMastHeight = 3000.f;

	/** Demi-dimensions (cm) de la boîte dessinée autour d'un nid du mod. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Debug")
	FVector DebugNestBoxExtent = FVector(250.f, 250.f, 300.f);

	/** Idem pour un spawner vanilla : plus petite, pour les distinguer au premier coup d'oeil. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Nests|Debug")
	FVector DebugSpawnerBoxExtent = FVector(150.f, 150.f, 150.f);

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Callback du timer : choisit au plus un nid et le laisse attaquer. */
	void Arbitrate();

	// --- Promotion des spawners de la carte (#31) ----------------------------

	/**
	 * Attache un UHP_NestComponent aux spawners HOSTILES de la carte qui n'en ont pas encore.
	 *
	 * Répété et pas fait une fois : le world partition charge et décharge les cellules au fil des
	 * déplacements du joueur. Les spawners d'une zone jamais visitée n'existent pas encore en
	 * mémoire — une passe unique au démarrage n'en verrait qu'une poignée.
	 */
	void PromoteWorldSpawners();

	/** Fait avancer les jauges, K nids par seconde, en tourniquet. */
	void AccumulateTick();

	/** Purge les assauts sortis de la fenêtre. */
	void PruneAssaults();

	UPROPERTY()
	TArray<FHP_ActiveAssault> ActiveAssaults;

	/**
	 * La mémoire vive des nids, y compris ceux dont la cellule est déchargée.
	 *
	 * TMap en jeu pour la recherche, TArray dans la sauvegarde (`SavedNests`) : c'est la forme la
	 * plus simple à relire d'une version du mod à l'autre, et le coût de l'aplatissement est payé
	 * une fois par sauvegarde.
	 */
	TMap<FName, FHP_NestSaveData> NestStates;

	UPROPERTY(SaveGame)
	TArray<FHP_NestSaveData> SavedNests;

	/** Soulagements en cours. Résorbés dans le tourniquet d'accumulation, purgés à zéro. */
	UPROPERTY(SaveGame)
	TArray<FHP_NestRelief> Reliefs;

	/** Une entrée par faction ayant perdu au moins un nid. Cinq lignes au maximum : un TArray suffit. */
	UPROPERTY(SaveGame)
	TArray<FHP_FactionGrievance> Grievances;

	/**
	 * Volumes d'atmosphère de la carte, mis en cache.
	 *
	 * `TActorIterator` visite TOUS les acteurs du monde ; le refaire à chaque nid promu coûterait,
	 * sur une carte avec une usine, des dizaines de milliers de visites par promotion. Les volumes
	 * ne bougent jamais : on les relit rarement (`BiomeVolumesRefresh`), le temps que le world
	 * partition ait fini d'en charger.
	 */
	TArray<TWeakObjectPtr<class AFGAtmosphereVolume>> BiomeVolumes;

	float BiomeVolumesTime = -1000.f;

	static constexpr float BiomeVolumesRefresh = 60.f;

	float LastAssaultTime = -10000.f;

	FTimerHandle ArbitrateTimerHandle;

	/** Callback du calque : ne redessine que si le joueur a bougé (les nids, eux, ne bougent pas). */
	void NestDebugTick();

	void DrawNestDebug(const FVector& ViewLocation);

	void ClearNestDebugLines();

	/**
	 * Lot de traits du calque ('HPND'). Le batcher est partagé (grille de menace, tracers de tir) :
	 * ClearBatch ne retire que le nôtre, là où un Flush effacerait tout.
	 */
	static constexpr uint32 NestDebugBatchId = 0x48504E44u;

	/** Nombre de spawners promus depuis le début de la partie (observabilité). */
	int32 PromotedCount = 0;

	int32 ReinforcedCount = 0;

	/** Phase appliquée au dernier passage, pour repérer un changement sans y brancher un délégué. */
	int32 LastAppliedPhase = -1;

	/** Où en est le tourniquet dans le registre des nids. */
	int32 AccumulateCursor = 0;

	float LastAccumulateTime = 0.f;

	FTimerHandle AccumulateTimerHandle;
	FTimerHandle PromoteTimerHandle;

	/** Texte du HUD, recalcule a 4 Hz : le fournisseur Slate, lui, est appele a chaque frame. */
	TArray<FString> NestHudCache;
	float NestHudCacheTime = -100.f;

	bool bNestDebugDraw = false;
	bool bNestDebugHasDrawn = false;
	FVector NestDebugLastLocation = FVector::ZeroVector;
	FTimerHandle NestDebugTimerHandle;
};
