#pragma once

#include "CoreMinimal.h"
#include "Containers/ArrayView.h"

/**
 * Réglages d'une passe de boids. Les poids sont sans unité ; les rayons en cm ; MaxSpeed en cm/s.
 *
 * La SÉPARATION n'est pas un effet visuel : à effectif égal, des mobs entassés coûtent LE DOUBLE
 * de mobs étalés — c'est mesuré (#70). Écarter, c'est payer moins ; d'où son poids par défaut
 * supérieur aux autres règles.
 */
struct FHP_SteeringParams
{
	float SeparationRadius = 400.f;
	float NeighborRadius   = 1200.f;
	float SeparationWeight = 3.f;
	float AlignmentWeight  = 1.f;
	float CohesionWeight   = 1.f;
	float SeekWeight       = 2.f;
	float MaxSpeed         = 450.f;
	/** En deçà de cette distance de la destination, la vitesse demandée décroît vers l'arrêt. */
	float ArriveRadius     = 800.f;
};

/** Un agent piloté : position/vitesse lues avant la passe, vitesse désirée écrite par la passe. */
struct FHP_SteeringAgent
{
	FVector Position = FVector::ZeroVector;
	FVector Velocity = FVector::ZeroVector;
	FVector DesiredVelocity = FVector::ZeroVector;

	/**
	 * Cible PERSONNELLE de cet agent — prioritaire sur la destination commune de la passe quand
	 * `bUseSeekTarget` est levé. C'est ce qui permet à un troupeau résident de vaquer (une orbite
	 * par mob) au lieu de converger en tas vers un point unique.
	 */
	FVector SeekTarget = FVector::ZeroVector;
	bool bUseSeekTarget = false;
};

/**
 * Les trois règles classiques — séparation, alignement, cohésion — plus une attraction vers une
 * destination. Le résultat est une VITESSE : c'est l'appelant qui la traduit en entrée de
 * `CharacterMovementComponent` (lequel reste actif et ne calcule aucun chemin).
 *
 * Nativement en 3D : les créatures volantes (v0.5) liront le Z gratuitement, sans navmesh ni
 * navigation à inventer. Les marcheurs, eux, aplatissent le Z côté appelant.
 */
namespace HP_FaunaSteering
{
	/**
	 * Une passe sur tous les agents. `Destination` nullptr = pas d'attraction (les trois règles
	 * seules) ; pour un groupe résident, passer l'ancre garde le troupeau à la maison.
	 *
	 * Grille spatiale interne, reconstruite à chaque passe : une boucle naïve est en O(n²), et à
	 * 1000 mobs elle annulerait tout le gain mesuré. Reconstruire coûte moins cher que maintenir —
	 * les agents bougent TOUS à chaque frame.
	 */
	void Steer(TArrayView<FHP_SteeringAgent> Agents, const FVector* Destination, const FHP_SteeringParams& Params);
}
