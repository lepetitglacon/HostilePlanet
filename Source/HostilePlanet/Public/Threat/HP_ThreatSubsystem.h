#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "FGSaveInterface.h"
#include "Threat/HP_ThreatGrid.h"
#include "HP_ThreatSubsystem.generated.h"

/** Prévient (UI, bracelet, nids...) quand la valeur globale de Threat change. */
DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FHPOnThreatChanged, float, NewThreat);

/**
 * Détail du calcul d'empreinte, terme par terme.
 * Sert au cheat /threat breakdown pour régler les coefficients en jeu, et au bracelet
 * s'il veut afficher la répartition.
 */
USTRUCT(BlueprintType)
struct FHPThreatBreakdown
{
	GENERATED_BODY()

	// --- Grandeurs brutes lues dans le jeu ---
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	int32 NumBuildings = 0;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PowerConsumedMW = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PlaytimeHours = 0.f;

	// --- Contributions (grandeur × coefficient) ---
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float BuildingsContribution = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PowerContribution = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PlaytimeContribution = 0.f;

	/** Somme des contributions, AVANT clamp à MaxThreat. */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float Total = 0.f;
};

/**
 * Cœur du système de Threat Level (module A du README).
 *
 * Détient LA valeur globale de menace (l'empreinte industrielle du joueur), la recalcule
 * périodiquement, et l'expose. Point d'accès unique lu par tous les autres systèmes.
 *
 * Persistance : c'est un AModSubsystem (SML) — donc un Actor spawné/retrouvé par nom via
 * USubsystemActorManager — qui implémente IFGSaveInterface. La valeur CurrentThreat est
 * marquée UPROPERTY(SaveGame), donc restaurée depuis la sauvegarde au chargement (un
 * UWorldSubsystem, lui, repartait toujours de zéro). Enregistré via
 * UHP_GameWorldModule::ModSubsystems.
 *
 * Modèle "Global + pression locale" : CurrentThreat = empreinte globale (nb bâtiments +
 * conso élec + temps de jeu), recalculée sur timer avec inertie (monte vite, descend lent).
 * La pression locale des nids s'ajoutera plus tard dans GetThreatAtLocation().
 */
UCLASS()
class HOSTILEPLANET_API AHP_ThreatSubsystem : public AModSubsystem, public IFGSaveInterface
{
	GENERATED_BODY()

public:
	/** Raccourci d'accès depuis n'importe quel UObject ayant un contexte de monde. */
	static AHP_ThreatSubsystem* Get(const UObject* WorldContext);

	// --- Menace globale -----------------------------------------------------

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	float GetThreat() const { return CurrentThreat; }

	/** Force la valeur globale (clampée) ET met le calcul auto en pause. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	void SetThreat(float NewThreat);

	/** Ajoute à la valeur globale ET met le calcul auto en pause. */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	void AddThreat(float Delta);

	// --- Calcul automatique de l'empreinte ----------------------------------

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	void SetAutoCompute(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	bool IsAutoComputeEnabled() const { return bAutoCompute; }

	/** Calcule l'empreinte MAINTENANT et remplit le détail terme par terme (ne modifie pas l'état). */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	FHPThreatBreakdown ComputeBreakdown() const;

	// --- Grille de menace ---------------------------------------------------

	/** La grille, en lecture. Sauvegardée avec ce subsystem (elle est un membre `SaveGame`). */
	const FHP_ThreatGrid& GetGrid() const { return Grid; }

	/**
	 * Rescan complet du monde : reconstruit toutes les cellules depuis les buildables placés.
	 *
	 * ⚠️ PROVISOIRE. C'est un `GetAllBuildablesRef()` complet — le même coût que le
	 * `ComputeBreakdown()` actuel, donc acceptable au début de partie et intenable à 20 000
	 * bâtiments. Les hooks `AddBuildable`/`RemoveBuildable` (#17) et le tourniquet (#18) le
	 * remplaceront par de l'incrémental ; cette méthode restera comme filet (chargement d'une
	 * partie sauvegardée avant la grille, `/threat grid rebuild`).
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	void RebuildGrid();

	/**
	 * Un buildable vient d'être posé / retiré : applique le DELTA à sa cellule, en O(1).
	 *
	 * Appelés par les hooks SML sur AFGBuildableSubsystem::AddBuildable / RemoveBuildable
	 * (voir HP_ThreatGridHooks.cpp). C'est ce qui remplace le rescan complet : on ne recompte
	 * pas 20 000 bâtiments pour apprendre qu'il y en a un de plus.
	 */
	void OnBuildableAdded(class AFGBuildable* Buildable);
	void OnBuildableRemoved(class AFGBuildable* Buildable);

	// --- Calque de debug : voir les cellules dans le monde -------------------

	/**
	 * Dessine les limites des cellules autour du joueur (`/threat grid show on|off`).
	 *
	 * Une grille est une abstraction invisible : tant qu'on ne voit pas OÙ une cellule commence
	 * et où elle s'arrête, « 14 bâtiments en (2,-4) » n'est pas vérifiable — on ne peut pas savoir
	 * si une machine est du bon côté de la frontière. C'est l'outil qui rend #17 (hooks) et #19
	 * (flou 3×3) debuggables autrement qu'en lisant des chiffres.
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	void SetGridDebugDraw(bool bEnabled);

	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	bool IsGridDebugDrawEnabled() const { return bGridDebugDraw; }

	/** Rayon d'affichage, en cellules autour de celle du joueur (2 => carré de 5×5). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	int32 GridDebugRadiusCells = 2;

	/**
	 * Période de VÉRIFICATION (s), pas de redessin : ce timer ne fait que comparer la cellule du
	 * joueur à celle du dernier tracé et sort aussitôt si elle n'a pas changé. Les traits, eux,
	 * sont persistants — on ne les repose qu'au franchissement d'une frontière.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugCheckInterval = 0.25f;

	/**
	 * Écart vertical (cm) au-delà duquel on repose le calque : on est sorti de la tranche
	 * dessinée. Volontairement grand — la paroi fait plusieurs dizaines de mètres, il faut un
	 * ascenseur ou un hypertube pour en sortir, pas un escalier.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugRedrawZDelta = 2000.f;

	/** Décalage vertical du repère par rapport au joueur (négatif = à ses pieds). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugZOffset = -90.f;

	/**
	 * Hauteur (cm) des PAROIS de la cellule courante, au-dessus et au-dessous du joueur.
	 *
	 * La cellule est une colonne de hauteur infinie : on ne peut évidemment pas la dessiner en
	 * entier, donc on en montre une tranche généreuse autour du joueur. Elle est assez haute pour
	 * qu'on n'en sorte pas en construisant normalement — donc pour que le calque n'ait pas à se
	 * redessiner quand on monte un étage.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugWallAbove = 5000.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugWallBelow = 2500.f;

	/** Espacement (cm) des anneaux horizontaux d'une paroi : ce qui la fait lire comme un mur. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugRingSpacing = 500.f;

	/** Hauteur (cm) des piquets aux coins des cellules VOISINES (elles restent au sol). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugPostHeight = 800.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugThickness = 6.f;

	/**
	 * Empreinte de cellule à partir de laquelle le calque affiche du ROUGE (l'échelle va de vert
	 * à rouge en passant par jaune). Ce n'est pas un seuil de gameplay : rien dans le mod ne lit
	 * cette valeur, elle ne règle que la lisibilité du calque. À retoucher à l'œil quand les
	 * coefficients d'empreinte bougeront.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Debug")
	float GridDebugFootprintForRed = 10.f;

	/** Couleur d'une cellule sur le calque : gris = pas de données, puis vert -> jaune -> rouge. */
	FLinearColor GridDebugColorFor(const FHP_ThreatCell* Data) const;

	// --- Menace ressentie à un endroit --------------------------------------

	/**
	 * Menace perçue à une position = socle GLOBAL + pression LOCALE.
	 *
	 * C'est CETTE méthode que le bracelet et les nids doivent appeler — jamais `GetThreat()`,
	 * qui ne connaît pas la géographie. Un nid planté au fond d'une forêt vierge doit se charger
	 * lentement même en fin de partie ; un nid collé à une raffinerie doit se charger vite même
	 * tôt. C'est la différence entre « le joueur est avancé » et « le joueur me marche dessus ».
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	float GetThreatAtLocation(const FVector& Location) const;

	/**
	 * Empreinte locale lissée autour d'une position (noyau 3×3 pondéré 1-2-4).
	 *
	 * Le lissage n'est pas cosmétique : sans lui, deux points distants d'un mètre de part et
	 * d'autre d'une frontière de cellule renverraient des valeurs franchement différentes, et un
	 * nid changerait d'avis en boucle selon le côté où l'on se tient.
	 */
	UFUNCTION(BlueprintCallable, Category = "HostilePlanet|Threat")
	float GetLocalFootprint(const FVector& Location) const;

	/** Poids de la pression locale dans la menace ressentie (le global est le socle). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Coeffs")
	float WeightLocalPressure = 1.f;

	UPROPERTY(BlueprintAssignable, Category = "HostilePlanet|Threat")
	FHPOnThreatChanged OnThreatChanged;

	// --- IFGSaveInterface (calqué sur AFGResourceSinkSubsystem) --------------

	virtual bool ShouldSave_Implementation() const override { return true; }
	virtual void PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostSaveGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PreLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion) override {}
	virtual void GatherDependencies_Implementation(TArray<UObject*>& out_dependentObjects) override {}
	virtual bool NeedTransform_Implementation() override { return false; }

	// --- Réglages (non sauvegardés : c'est du tuning piloté par le code) -----

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float MaxThreat = 100.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float RecomputeInterval = 2.f;

	/**
	 * Débit du tourniquet, en cellules par seconde. C'est LE curseur coût/fraîcheur de la grille :
	 * une base de 200 cellules est intégralement rafraîchie en 10 s à 20/s. Monter ce chiffre rend
	 * la menace plus réactive et coûte plus cher, le baisser fait l'inverse.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float CellsPerSecond = 20.f;

	/** Période du tourniquet (s). Plus court = grain plus fin, même débit. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float RefreshTickInterval = 0.25f;

	/**
	 * Inertie : le Threat MONTE vite mais DESCEND lentement.
	 * Vitesse de montée (points/s). Élevé = quasi instantané.
	 */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float ThreatRiseRate = 100.f;

	/** Vitesse de descente (points/s). Faible = la menace persiste. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat")
	float ThreatFallRate = 1.f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Coeffs")
	float WeightBuildings = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Coeffs")
	float WeightPowerMW = 0.05f;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "HostilePlanet|Threat|Coeffs")
	float WeightPlaytimeHours = 0.5f;

	/**
	 * Écrase les réglages ci-dessus avec ceux de la config du mod (menu Mods /
	 * FactoryGame/Configs/HostilePlanet.cfg).
	 *
	 * Appelée une seule fois, au BeginPlay. La config est la valeur de DÉPART, pas la vérité
	 * permanente : les commandes de chat continuent d'écrire directement dans les UPROPERTY,
	 * et ces overrides runtime ne sont pas persistés.
	 */
	void ApplyConfig();

protected:
	// AModSubsystem exige d'appeler Super sur BeginPlay/EndPlay.
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Callback du timer : recalcule et applique l'empreinte (avec inertie) si l'auto est actif. */
	void RecomputeThreat();

	/**
	 * Tourniquet : recalcule au plus `CellsPerSecond` cellules par seconde, priorité aux *dirty*.
	 *
	 * Deux raisons de ne PAS tout recalculer d'un bloc. D'abord lisser le CPU : démanteler une
	 * usine entière salit des dizaines de cellules d'un coup, et les traiter dans la même frame
	 * ferait un à-coup visible. Ensuite parce que ce balayage sert AUSSI à rafraîchir les
	 * cellules propres — l'état de production d'une machine change sans que personne ne
	 * construise quoi que ce soit, donc aucun hook ne peut nous prévenir.
	 */
	void RefreshTick();

	/** Recalcule une cellule à partir de son index de bâtiments. Purge les pointeurs morts. */
	void RefreshCell(FHP_ThreatCell& Cell);

	/** Conso nominale (MW) d'un buildable — 0 s'il ne consomme pas. Partagé rescan / incrémental. */
	static float GetBuildableNominalPowerMW(const class AFGBuildable* Buildable);

	/** Conso RÉELLE (MW) : 0 si la machine ne produit pas ou n'est pas alimentée. */
	static float GetBuildableActivePowerMW(const class AFGBuildable* Buildable);

	/** Cellules en attente de recalcul, dans l'ordre où elles ont été salies. */
	TArray<FIntPoint> DirtyQueue;

	/** Balayage de fond : instantané des clés, et où on en est. Régénéré une fois épuisé. */
	TArray<FIntPoint> SweepKeys;
	int32 SweepIndex = 0;

	FTimerHandle RefreshTimerHandle;

	/** Applique une nouvelle valeur globale (clampée) et diffuse le changement. Usage interne. */
	void ApplyThreat(float NewThreat);

	/** Valeur globale de menace — PERSISTÉE dans la sauvegarde. */
	UPROPERTY(SaveGame)
	float CurrentThreat = 0.f;

	/**
	 * La grille (cellules de 100 m). Persistée avec le subsystem.
	 *
	 * Elle est aujourd'hui reconstruite du monde à chaque recalcul, donc la sauvegarder ne change
	 * encore rien au comportement. C'est volontaire : dès #17/#18, la grille devient incrémentale
	 * et le monde ne suffira plus à la reconstituer (les cellules porteront de l'historique que
	 * les buildables ne portent pas). Poser la persistance maintenant évite d'avoir à casser un
	 * format de sauvegarde plus tard.
	 */
	UPROPERTY(SaveGame)
	FHP_ThreatGrid Grid;

	/**
	 * Le calcul auto tourne-t-il ? Persisté (si le joueur l'a figé, ça survit au reload).
	 * Par défaut OFF : le Threat reste inerte tant qu'on ne l'active pas (`/threat auto on`),
	 * pour ne pas interférer avec les tests de la boucle de siège / des hordes.
	 */
	UPROPERTY(SaveGame)
	bool bAutoCompute = false;

	FTimerHandle RecomputeTimerHandle;

	/** Callback du timer de debug : ne redessine QUE si le joueur a change de cellule. */
	void GridDebugTick();

	/** Repose le quadrillage centre sur `Center`, a l'altitude `Z`. Efface l'ancien d'abord. */
	void DrawGridDebug(const FIntPoint& Center, float Z);

	/** Retire nos traits — et seulement les nôtres, via le BatchID. */
	void ClearGridDebugLines();

	/**
	 * Identifiant de lot de nos traits ('HPGD'). Le batcher du monde est partagé (les tourelles y
	 * posent leurs tracers) : un `Flush()` global effacerait leurs traits en même temps que les
	 * nôtres. `ClearBatch(BatchID)` ne retire que ce lot.
	 */
	static constexpr uint32 GridDebugBatchId = 0x48504744u;

	/** Cellule et altitude du dernier tracé, pour savoir s'il faut le refaire. */
	FIntPoint GridDebugCenter = FIntPoint::ZeroValue;
	float GridDebugLastZ = 0.f;
	bool bGridDebugHasDrawn = false;

	/**
	 * Compteur incrémenté à chaque fois que le CONTENU de la grille change (empreinte recalculée,
	 * rescan). Détecteur de changement à moindre coût pour le calque : maintenant que la couleur
	 * dépend de l'empreinte, ajouter une machine à une cellule déjà occupée doit repeindre —
	 * comparer le nombre de cellules ne l'aurait pas vu. Comparer un entier évite en même temps
	 * de repeindre toutes les 2 s pour rien, ce qui annulerait l'intérêt des traits persistants.
	 */
	uint32 GridRevision = 0;

	/** Révision de la grille au moment du dernier tracé du calque. */
	uint32 GridDebugLastRevision = 0;

	/**
	 * Calque de debug actif ? NON persisté et hors `UPROPERTY(SaveGame)` : recharger une partie
	 * ne doit pas ressusciter un quadrillage qu'on avait allumé trois heures plus tôt.
	 */
	bool bGridDebugDraw = false;

	FTimerHandle GridDebugTimerHandle;
};
