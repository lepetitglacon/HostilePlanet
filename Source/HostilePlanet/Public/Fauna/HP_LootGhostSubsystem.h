#pragma once

#include "CoreMinimal.h"
#include "Subsystem/ModSubsystem.h"
#include "HP_LootGhostSubsystem.generated.h"

/**
 * LES TAS DE VIANDE NE BLOQUENT PLUS PERSONNE — demande du 2026-08-12, séparée du vacuum (#87).
 *
 * Après une vague, le loot des créatures jonche le périmètre et chaque morceau a une collision :
 * on butte dedans en courant. Ce subsystem retire, en continu, la réponse de collision **Pawn**
 * des loots nés EN COURS DE JEU — le discriminant est `RF_WasLoaded`, le même que
 * `/fauna loot clean` et que le vacuum : les baies, limaces et minerais PLACÉS dans la carte ne
 * sont pas touchés.
 *
 * On ne coupe QUE le canal Pawn : le sol (WorldStatic) continue de porter le loot — sinon il
 * resterait suspendu dans le vide ou passerait sous la carte — et la visée du ramassage à la
 * main (E) continue de marcher.
 *
 * POURQUOI UN SUBSYSTEM À PART ET PAS LE FAUNADIRECTOR : le BeginPlay du director est
 * volontairement vide depuis l'enquête crash de la v0.3 — tout y démarre éteint. Un timer de
 * confort n'a rien à faire dans ce champ de mines ; ici il vit seul, trivial, et ne dépend de
 * rien.
 */
UCLASS()
class HOSTILEPLANET_API AHP_LootGhostSubsystem : public AModSubsystem
{
	GENERATED_BODY()

public:
	/** Période (s) du balayage. Les pickups runtime sont peu nombreux : c'est bon marché. */
	UPROPERTY(EditDefaultsOnly, Category = "HostilePlanet|Loot")
	float SweepPeriod = 5.f;

protected:
	virtual void BeginPlay() override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;

private:
	/** Un balayage : tout loot runtime du monde devient transparent aux Pawns. */
	void GhostSweep();

	FTimerHandle SweepTimerHandle;
};
