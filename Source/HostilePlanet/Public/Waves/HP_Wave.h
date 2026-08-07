#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "HP_Wave.generated.h"

class AFGCreature;

/** Où en est une vague dans sa vie. Trois états, et un seul chemin d'un à l'autre. */
UENUM()
enum class EHP_WaveState : uint8
{
	/** Elle avance vers sa cible, personne ne l'a encore vue. */
	Traveling,
	/** Elle est arrivée, personne n'est là : elle démolit à distance, tour par tour. */
	Resolving,
	/** Elle s'est dissoute en vraies créatures ; ce sont elles qui portent l'assaut désormais. */
	Materialized,
	/** Terminée. Le subsystem la retire au tour suivant. */
	Finished,
};

/** Pourquoi une vague s'est terminée — l'alerte ne dit pas la même chose selon le cas (#51). */
UENUM()
enum class EHP_WaveOutcome : uint8
{
	/** Encore en cours. */
	None,
	/** Les défenses du joueur l'ont vidée de son effectif. */
	Repelled,
	/** Le joueur a tué la dernière créature matérialisée. */
	Killed,
	/** Plus rien à casser dans la cellule visée : elle repart bredouille. */
	NothingLeft,
	/** Terminée à la main (`/wave kill`). */
	Cancelled,
};

/**
 * UNE ATTAQUE DE NID EN VOYAGE — l'objet qui manquait (#50, #51).
 *
 * LE PROBLÈME. `AHP_SiegeSubsystem::LaunchAssault()` fait apparaître les créatures TOUT DE SUITE,
 * autour du nid. Si le joueur est à 3 km, ces créatures existent quand même : elles marchent vers
 * une usine que personne ne regarde, avec leur IA, leur navmesh et leur coût. Et quand le world
 * partition décharge la zone, `AFGCreatureSubsystem::DespawnCreaturesInlevel` les efface —
 * l'attaque n'a jamais eu lieu. Un mod dont les attaques ne se produisent que sous les yeux du
 * joueur ne harcèle personne.
 *
 * CE QU'ON MET À LA PLACE. Une attaque devient un OBJET qui part, met du temps à arriver, et ne
 * devient des créatures qu'au moment utile. Tant que personne n'est là, c'est une poignée de
 * nombres qui avance en ligne droite ; dès qu'un joueur approche, elle se dissout en vraies
 * créatures et le siège existant reprend la main, inchangé.
 *
 * POURQUOI UN ACTEUR ALORS QUE #50 DISAIT « AUCUN ACTEUR ». Il faut bien quelque chose qui porte le
 * trajet, l'effectif et l'alerte entre le départ et l'arrivée. Un acteur coûte ici moins que ce
 * qu'il remplace : UNE vague au lieu de six créatures avec leur IA.
 *
 * ⚠️ IL NE FAUT SURTOUT PAS LUI DONNER D'`Owner`. C'est le seul vrai piège du système, et il est
 * silencieux. `bIsSpatiallyLoaded` n'existe pas en Shipping (déclaré sous `WITH_EDITORONLY_DATA`) :
 * ce n'est donc PAS ce drapeau qui fait survivre la vague. Ce qui la fait survivre, c'est
 * `UWorld::SpawnActor` sans `Owner` ni `OverrideLevel`, qui la place dans le PersistentLevel — le
 * seul niveau que le world partition ne décharge jamais. Donner le nid comme `Owner` (le réflexe
 * naturel : « la vague appartient au nid ») la ferait naître dans le package de la CELLULE du nid,
 * et elle serait détruite avec elle, exactement comme les créatures qu'on cherche à remplacer.
 * Le lien vers le nid se porte donc en DONNÉE (`NestKey`), jamais en propriété d'acteur.
 *
 * Autorité uniquement, comme tout le reste du mod (nids, siège).
 */
UCLASS()
class HOSTILEPLANET_API AHP_Wave : public AActor
{
	GENERATED_BODY()

public:
	AHP_Wave();

	// --- Ce qu'une vague sait d'elle-même ------------------------------------

	/**
	 * Nid d'origine, par CLÉ et pas par pointeur (`AHP_NestDirector::MakeNestKey`).
	 *
	 * Même raison qu'ailleurs dans le mod : le nid est un composant attaché à un acteur du niveau,
	 * il meurt avec sa cellule. Une vague partie d'un nid dont le joueur s'est éloigné doit
	 * continuer son chemin — elle ne peut donc pas dépendre de la présence du nid en mémoire.
	 */
	UPROPERTY()
	FName NestKey;

	/** D'où elle est partie. Sert à l'alerte (direction) et à la distance parcourue. */
	UPROPERTY()
	FVector OriginLocation = FVector::ZeroVector;

	/** Cellule de la grille de menace visée. C'est elle qu'on abîme en résolution abstraite. */
	UPROPERTY()
	FIntPoint TargetCell = FIntPoint::ZeroValue;

	/** Point visé dans cette cellule. */
	UPROPERTY()
	FVector TargetLocation = FVector::ZeroVector;

	/**
	 * Effectif restant. C'est LA donnée partagée par les deux modes de résolution : la vague
	 * matérialisée spawne ce nombre de créatures, la vague abstraite le décrémente sous les tirs.
	 * Le porter ici et pas dans le mode de résolution est ce qui garantit qu'un écart entre les
	 * deux soit un écart de TAUX, jamais de nature.
	 */
	UPROPERTY()
	int32 Count = 0;

	/** Effectif au départ, gardé pour l'alerte (« 4/6 ») et le débriefing. */
	UPROPERTY()
	int32 InitialCount = 0;

	/** Force d'une créature, en dégâts d'intégrité par seconde de résolution abstraite. */
	UPROPERTY()
	float Strength = 1.f;

	/** Temps monde du départ. Sert à l'affichage (« partie il y a 40 s »). */
	UPROPERTY()
	float StartTime = 0.f;

	/**
	 * Temps monde de la matérialisation. Sert au sursis avant de conclure « toutes mortes ».
	 *
	 * Le siège fait naître ses créatures ÉTALÉES sur plusieurs frames : au tour de timer qui suit la
	 * matérialisation, il est parfaitement normal qu'il n'y en ait qu'une poignée — voire aucune si
	 * la première est morte entre-temps. Conclure tout de suite ferait disparaître l'assaut.
	 */
	UPROPERTY()
	float MaterializedTime = 0.f;

	UPROPERTY()
	EHP_WaveState State = EHP_WaveState::Traveling;

	UPROPERTY()
	EHP_WaveOutcome Outcome = EHP_WaveOutcome::None;

	/**
	 * Tentatives de matérialisation refusées par le siège (plafond de créatures atteint).
	 *
	 * Observable dans `/wave list` : une vague qui reste « en route » à côté du joueur avec un
	 * compteur qui monte n'est pas en panne, elle attend de la place. Sans ce chiffre, les deux
	 * situations se ressemblent exactement.
	 */
	UPROPERTY()
	int32 FailedMaterializations = 0;

	// --- Opérations ----------------------------------------------------------

	/** Distance (cm) restante jusqu'à la cible. */
	float GetRemainingDistance() const;

	/** Avance de `Distance` cm vers la cible. True si elle vient d'arriver. */
	bool AdvanceBy(float Distance);

	/** Créature née de cette vague : elle la suit pour savoir quand la dernière est morte (#51). */
	void RegisterCreature(AFGCreature* Creature);

	/** Créatures de cette vague encore vivantes. Purge les références mortes au passage. */
	int32 CountAliveCreatures();

	/** A-t-elle fait naître au moins une créature ? (distingue « 0 vivante » de « jamais spawné ») */
	bool HasMaterializedCreatures() const { return bHasSpawned; }

	/** Termine la vague. Le subsystem la retirera et la détruira au tour suivant. */
	void Finish(EHP_WaveOutcome InOutcome);

	/** Libellé court de l'état, pour `/wave list` et le HUD. */
	FString GetStateLabel() const;

	/** Libellé de l'issue, pour le message de fin d'alerte. */
	FString GetOutcomeLabel() const;

private:
	/** Créatures nées de cette vague. Weak : la vague ne retient rien en vie. */
	TArray<TWeakObjectPtr<AFGCreature>> Creatures;

	/**
	 * Au moins une créature a été spawnée. Un simple `Creatures.Num() > 0` ne suffit pas : les
	 * références s'invalident à la mort, et une vague dont toutes les créatures sont mortes
	 * ressemblerait alors à une vague qui n'en a jamais eu — donc à une vague qu'on ne terminerait
	 * jamais.
	 */
	bool bHasSpawned = false;
};
