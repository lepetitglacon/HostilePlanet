#pragma once

#include "CoreMinimal.h"
#include "HP_ThreatCell.generated.h"

/**
 * Une cellule de la grille de menace : une COLONNE XY de 100 m, hauteur infinie.
 *
 * Décision de roadmap : pas de grille 3D. Une usine est un objet vertical (mineur au sol,
 * fonderie sur une plateforme, convoyeurs au-dessus) — la découper en tranches de hauteur
 * multiplierait les cellules sans rien apporter à la question qu'on pose vraiment, qui est
 * « où, sur la carte, le joueur pèse-t-il ? ». `MinZ` / `MaxZ` sont donc des ATTRIBUTS de la
 * colonne (jusqu'où elle s'étend), pas un axe d'indexation.
 *
 * Ce que la cellule stocke est volontairement BRUT (nombre de bâtiments, conso nominale) plus
 * l'empreinte qui en dérive. Garder les grandeurs sources permet de retoucher les coefficients
 * sans rescanner le monde — et c'est ce que `/threat breakdown` affiche déjà pour le global.
 *
 * ⚠️ CONSO NOMINALE, pas consommée. La conso réelle (machine effectivement en production) est
 * lue par le rafraîchissement roulant (#18) : elle change à chaque seconde, elle n'a rien à
 * faire dans un état persistant.
 */
USTRUCT(BlueprintType)
struct HOSTILEPLANET_API FHP_ThreatCell
{
	GENERATED_BODY()

	// --- Grandeurs brutes ---------------------------------------------------

	/** Nombre de buildables dont l'origine tombe dans cette colonne. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	int32 NumBuildables = 0;

	/** Somme des consommations NOMINALES (MW) des machines de la colonne. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PowerNominalMW = 0.f;

	/**
	 * Consommation RÉELLE (MW) : seules les machines effectivement en production et alimentées.
	 *
	 * `BlueprintReadOnly` mais PAS `SaveGame` — c'est un instantané, il se recalcule en quelques
	 * secondes au chargement. Le sauvegarder ne ferait que garantir qu'il est faux au reload
	 * (l'usine repart, les machines mettent un moment à se remettre en production).
	 */
	UPROPERTY(BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float PowerActiveMW = 0.f;

	// --- Empreinte dérivée --------------------------------------------------

	/**
	 * Empreinte accumulée de la cellule = ce que les nids liront (#19, #32).
	 * Dérivée des grandeurs brutes par les coefficients du subsystem, pas saisie à la main.
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float Footprint = 0.f;

	// --- Étendue verticale (attributs, PAS un axe de grille) ----------------

	/** Z du buildable le plus bas de la colonne. Sans objet si `bHasExtent` est faux. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float MinZ = 0.f;

	/** Z du buildable le plus haut de la colonne. */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	float MaxZ = 0.f;

	/**
	 * MinZ/MaxZ ont-ils un sens ? Un booléen explicite plutôt qu'une sentinelle (±BIG_NUMBER) :
	 * une sentinelle qui traverse une sauvegarde puis un changement de version est un piège,
	 * et `MinZ == MaxZ == 0` est une valeur légitime (tout au niveau de la mer).
	 */
	UPROPERTY(SaveGame, BlueprintReadOnly, Category = "HostilePlanet|Threat")
	bool bHasExtent = false;

	// --- État de travail (NON persisté) -------------------------------------

	/**
	 * Cellule à recalculer. Volontairement hors `UPROPERTY` : c'est de l'état de travail, pas
	 * de l'état de jeu. Au chargement d'une partie, tout est propre par construction — une save
	 * qui restaurerait des cellules « sales » ferait travailler le tourniquet (#18) pour rien.
	 * Posé par les hooks AddBuildable/RemoveBuildable (#17).
	 */
	bool bDirty = false;

	/**
	 * Les buildables de cette colonne. Runtime pur (ni `UPROPERTY` ni `SaveGame`) : le monde est
	 * la source de vérité, `RebuildGrid()` le reconstruit au chargement.
	 *
	 * C'est cet index qui permet de recalculer une cellule SANS parcourir le monde entier — donc
	 * de lire l'état réel des machines (en production ou non) et de recalculer une étendue
	 * verticale EXACTE, y compris après un démantèlement. Sans lui, `MaxZ` ne pouvait que croître.
	 *
	 * `TWeakObjectPtr` : la grille ne doit retenir aucun bâtiment en vie. Les pointeurs devenus
	 * invalides sont purgés au passage du tourniquet.
	 */
	TArray<TWeakObjectPtr<class AFGBuildable>> Buildables;

	// --- Opérations ---------------------------------------------------------

	/** Colonne vide = plus aucun buildable. Candidate à la suppression (stockage creux). */
	bool IsEmpty() const { return NumBuildables <= 0; }

	/** Étend l'intervalle vertical pour englober `Z`. Premier appel : initialise min ET max. */
	void NoteZ(float Z)
	{
		if (!bHasExtent)
		{
			MinZ = Z;
			MaxZ = Z;
			bHasExtent = true;
			return;
		}
		MinZ = FMath::Min(MinZ, Z);
		MaxZ = FMath::Max(MaxZ, Z);
	}

	/** Remet les accumulateurs à zéro avant un recalcul. Ne touche PAS à `bDirty` (l'appelant décide). */
	void ResetAccumulators()
	{
		NumBuildables = 0;
		PowerNominalMW = 0.f;
		PowerActiveMW = 0.f;
		Footprint = 0.f;
		MinZ = 0.f;
		MaxZ = 0.f;
		bHasExtent = false;
	}
};
