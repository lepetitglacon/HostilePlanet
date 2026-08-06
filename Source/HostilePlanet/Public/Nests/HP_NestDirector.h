#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_NestDirector.generated.h"

class UHP_NestComponent;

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
class HOSTILEPLANET_API AHP_NestDirector : public AModSubsystem
{
	GENERATED_BODY()

public:
	static AHP_NestDirector* Get(const UObject* WorldContext);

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
