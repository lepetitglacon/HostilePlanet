#include "Creatures/HP_Creature.h"

#include "Engine/World.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPCreature, Log, All);

namespace
{
	/**
	 * Persistance armée ? ÉTEINTE par défaut — voir le commentaire de `SetPersistenceEnabled`.
	 *
	 * Une variable de PROCESSUS et non un `UPROPERTY` : `EnsurePersistent` est statique et appelée
	 * depuis des endroits qui n'ont pas de subsystem sous la main (le `BeginPlay` d'une créature).
	 * Remise à zéro nulle part : elle ne s'allume que par cheat, et un rechargement de partie doit
	 * repartir éteint — ce qui est le cas puisque le processus redémarre... sauf entre deux parties
	 * d'une même session, où il faut la rallumer à la main. C'est voulu : tant que le mécanisme est
	 * suspect, il ne doit jamais s'armer tout seul.
	 */
	bool GHPCreaturePersistenceEnabled = false;
}

void AHP_Creature::SetPersistenceEnabled(bool bEnabled)
{
	GHPCreaturePersistenceEnabled = bEnabled;
	UE_LOG(LogHPCreature, Log, TEXT("[HP] Persistance des creatures = %s."), bEnabled ? TEXT("ON") : TEXT("OFF"));
}

bool AHP_Creature::IsPersistenceEnabled()
{
	return GHPCreaturePersistenceEnabled;
}

void AHP_Creature::EnsurePersistent(AFGCreature* Creature)
{
	// ⚠️ SORTIE PAR DÉFAUT. Ce mécanisme a causé deux crashes en une journée et repose entièrement
	// sur des suppositions (corps SML vides) : il ne s'arme que si on le demande explicitement.
	// Voir `SetPersistenceEnabled` et #68.
	if (!GHPCreaturePersistenceEnabled)
	{
		return;
	}

	if (!IsValid(Creature))
	{
		return;
	}

	// ⚠️ GARDE ANTI-APPEL PRÉCOCE, payée par un crash au chargement de toute sauvegarde.
	//
	// `SetIsPersistent()` diffuse `mOnCreaturePersistenceChanged`, que `AFGCreatureSubsystem` écoute,
	// et `ClearKillOrphanTimer()` va chercher le TimerManager du monde. Appelées depuis
	// `PostLoadGame` — c'est-à-dire depuis `AFGGameMode::InitGameState()`, avant que le monde soit
	// initialisé — les deux touchent des systèmes qui n'existent pas encore, et le jeu meurt sans
	// message exploitable (l'inlining déplace même la ligne du callstack).
	//
	// On teste le MONDE et non l'acteur : `HasActorBegunPlay()` est encore faux PENDANT `BeginPlay`,
	// donc il neutraliserait l'appel légitime de `AHP_Creature::BeginPlay()`. `HasBegunPlay()` sur le
	// monde, lui, sépare exactement les deux situations — faux pendant `InitGameState`, vrai dès que
	// la partie tourne. Un appelant trop pressé ne fait plus rien, et la ré-assertion périodique
	// rattrape au premier tour de boucle.
	const UWorld* World = Creature->GetWorld();
	if (!World || !World->HasBegunPlay())
	{
		return;
	}

	// L'ordre compte. `SetIsPersistent` d'abord : c'est le drapeau durable, celui que le subsystem
	// consulte pour ranger la créature dans sa liste des persistantes. Le désamorçage du timer
	// n'est qu'un rattrapage du fait qu'on n'a pas de spawner.
	if (!Creature->IsPersistent())
	{
		Creature->SetIsPersistent(true);
	}

	// Ré-appelé à chaque passage et pas seulement au spawn : on ne sait pas QUAND le jeu arme le
	// timer d'orphelin (le stub est vide). S'il l'arme après le BeginPlay, un unique appel au spawn
	// serait sans effet — et la créature disparaîtrait quelques secondes plus tard, ce qui
	// ressemblerait à tout sauf à un problème de timer.
	Creature->ClearKillOrphanTimer();
}

void AHP_Creature::BeginPlay()
{
	Super::BeginPlay();

	// APRÈS Super, jamais avant : si le timer d'orphelin est armé dans `AFGCreature::BeginPlay()`,
	// le désamorcer avant reviendrait à annuler un timer qui n'existe pas encore.
	EnsurePersistent(this);
}
