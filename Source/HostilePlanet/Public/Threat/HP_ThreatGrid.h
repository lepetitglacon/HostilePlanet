#pragma once

#include "CoreMinimal.h"
#include "Threat/HP_ThreatCell.h"
#include "HP_ThreatGrid.generated.h"

/**
 * La grille de menace : conteneur creux de FHP_ThreatCell, indexé par colonne de 100 m.
 *
 * STOCKAGE CREUX — seules les cellules touchées par le joueur existent. La carte de Satisfactory
 * fait ~ 750 km² : une grille dense de 100 m ferait 75 000 cellules, dont 99 % vides pour
 * toujours. Une `TMap` n'en garde que ce qui existe (une grosse base = quelques centaines de
 * cellules), et `PruneEmptyCells()` rend au vide ce que le joueur démonte.
 *
 * POURQUOI UNE USTRUCT ET PAS UN UOBJECT (l'issue disait `UHP_ThreatGrid`) — la grille doit être
 * sauvegardée avec `AHP_ThreatSubsystem`. Le système de sauvegarde du jeu sérialise les acteurs
 * et les objets qui implémentent `IFGSaveInterface` ; un `UObject` sous-objet qui ne l'implémente
 * pas verrait ses données silencieusement perdues au reload. En struct membre, la grille emprunte
 * le chemin de sérialisation DÉJÀ PROUVÉ de `CurrentThreat` : un seul mécanisme, pas deux.
 *
 * GRANULARITÉ NON TUNABLE — `CellSizeCm` est une constante de compilation, contrairement au reste
 * des réglages du mod. La taille de cellule est la CLÉ de la map : la changer sur une partie en
 * cours ne redimensionne rien, elle réinterprète des coordonnées existantes et déplace toute
 * l'usine du joueur dans de mauvaises cellules. Si elle doit bouger un jour, ce sera avec une
 * migration de sauvegarde (v0.7), pas avec un curseur.
 */
USTRUCT()
struct HOSTILEPLANET_API FHP_ThreatGrid
{
	GENERATED_BODY()

	/** Côté d'une cellule, en centimètres (unité monde d'Unreal). 10 000 cm = 100 m. */
	static constexpr float CellSizeCm = 10000.f;

	// --- Quantification -----------------------------------------------------

	/**
	 * Position monde -> coordonnées de cellule.
	 * `FloorToInt` et pas une troncature : sur les X/Y négatifs (moitié de la carte), une
	 * troncature replierait -0,5 et +0,5 sur la même cellule 0, qui serait deux fois plus large
	 * que les autres pile à l'origine du monde.
	 */
	static FIntPoint LocationToCell(const FVector& Location)
	{
		return FIntPoint(
			FMath::FloorToInt(Location.X / CellSizeCm),
			FMath::FloorToInt(Location.Y / CellSizeCm));
	}

	/** Centre XY de la cellule (Z = 0). Sert au HUD de debug (#22) et au ciblage des nids (#33). */
	static FVector CellCenter(const FIntPoint& Cell)
	{
		return FVector(
			(static_cast<float>(Cell.X) + 0.5f) * CellSizeCm,
			(static_cast<float>(Cell.Y) + 0.5f) * CellSizeCm,
			0.f);
	}

	// --- Accès -------------------------------------------------------------

	/** Cellule existante, ou nullptr. Ne crée RIEN : lire la grille ne doit pas la faire grossir. */
	const FHP_ThreatCell* Find(const FIntPoint& Cell) const { return Cells.Find(Cell); }

	FHP_ThreatCell* Find(const FIntPoint& Cell) { return Cells.Find(Cell); }

	/** Cellule contenant `Location`, ou nullptr si le joueur n'a jamais rien construit là. */
	const FHP_ThreatCell* FindAtLocation(const FVector& Location) const
	{
		return Find(LocationToCell(Location));
	}

	/** Cellule existante ou créée vide. À n'appeler que quand on s'apprête à y écrire. */
	FHP_ThreatCell& FindOrAdd(const FIntPoint& Cell) { return Cells.FindOrAdd(Cell); }

	const TMap<FIntPoint, FHP_ThreatCell>& GetCells() const { return Cells; }

	/** Accès en écriture, pour les passes qui retouchent toutes les cellules (calcul d'empreinte). */
	TMap<FIntPoint, FHP_ThreatCell>& GetCellsMutable() { return Cells; }

	int32 NumCells() const { return Cells.Num(); }

	/** Vide la grille (rebuild complet, changement de partie). */
	void Reset() { Cells.Reset(); }

	// --- Entretien ---------------------------------------------------------

	/**
	 * Marque une cellule à recalculer, en la créant si besoin.
	 * Créer à ce moment-là est voulu : `RemoveBuildable` (#17) doit pouvoir salir la cellule d'un
	 * bâtiment qui vient de disparaître, même si c'était le dernier — sinon plus personne ne
	 * remettrait son empreinte à zéro et la menace resterait figée sur un vide.
	 */
	void MarkDirty(const FIntPoint& Cell) { FindOrAdd(Cell).bDirty = true; }

	void MarkDirtyAtLocation(const FVector& Location) { MarkDirty(LocationToCell(Location)); }

	/** Coordonnées des cellules en attente de recalcul (tourniquet de #18). */
	TArray<FIntPoint> GetDirtyCells() const
	{
		TArray<FIntPoint> Out;
		for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Cells)
		{
			if (Pair.Value.bDirty)
			{
				Out.Add(Pair.Key);
			}
		}
		return Out;
	}

	/** Supprime les colonnes sans buildable. Renvoie le nombre de cellules rendues au vide. */
	int32 PruneEmptyCells()
	{
		TArray<FIntPoint> ToRemove;
		for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Cells)
		{
			if (Pair.Value.IsEmpty() && !Pair.Value.bDirty)
			{
				ToRemove.Add(Pair.Key);
			}
		}
		for (const FIntPoint& Key : ToRemove)
		{
			Cells.Remove(Key);
		}
		return ToRemove.Num();
	}

	/** Somme des empreintes de toutes les cellules — la base du global agrégé (#20). */
	float SumFootprint() const
	{
		float Total = 0.f;
		for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Cells)
		{
			Total += Pair.Value.Footprint;
		}
		return Total;
	}

private:
	/**
	 * Les cellules. `FIntPoint` a son propre sérialiseur (et son `GetTypeHash`), donc la map
	 * traverse la sauvegarde sans traitement particulier.
	 */
	UPROPERTY(SaveGame)
	TMap<FIntPoint, FHP_ThreatCell> Cells;
};
