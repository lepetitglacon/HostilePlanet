#include "Siege/HP_HogLikeBuildableAttackComponent.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Creatures/HP_Creature.h"
#include "Nests/HP_BuildableNest.h"
#include "Creature/FGCreature.h"
#include "Creature/FGAction.h"
#include "Creature/Actions/FGCreatureActionCharge.h"
#include "AI/FGCreatureController.h"
#include "AIController.h"
#include "BrainComponent.h"
#include "FGHealthComponent.h"
#include "FGBuildableSubsystem.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableFactory.h"
#include "Buildables/FGBuildableGenerator.h"
#include "Buildables/FGBuildableConveyorBase.h"
#include "Buildables/FGBuildablePipeBase.h"
#include "Buildables/FGBuildableTradingPost.h"
#include "Buildables/FGBuildableHubTerminal.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UHP_HogLikeBuildableAttackComponent::UHP_HogLikeBuildableAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHP_HogLikeBuildableAttackComponent::SetMarchTarget(const FVector& InTarget)
{
	MarchTarget = InTarget;
	bHasMarchTarget = true;
}

void UHP_HogLikeBuildableAttackComponent::BeginPlay()
{
	Super::BeginPlay();

	// L'IA ne tourne que côté autorité (serveur / solo).
	if (AActor* Owner = GetOwner())
	{
		if (Owner->GetLocalRole() != ROLE_Authority)
		{
			return;
		}
	}

	// Sens d'orbite tiré au hasard : une horde ne tourne pas toute dans le même sens.
	bOrbitClockwise = FMath::RandBool();

	// La mort doit couper la boucle IMMÉDIATEMENT : le cadavre reste quelques secondes dans le
	// monde (ragdoll) et, sans ça, on continuerait à le piloter -> crash différé.
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Health->DeathDelegate.AddDynamic(this, &UHP_HogLikeBuildableAttackComponent::OnCreatureDied);
		}
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			SiegeTimerHandle, this, &UHP_HogLikeBuildableAttackComponent::UpdateSiege,
			UpdateInterval, /*bLoop=*/true, /*FirstDelay=*/0.5f);
	}
}

void UHP_HogLikeBuildableAttackComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		if (UFGHealthComponent* Health = Creature->GetHealthComponent())
		{
			Health->DeathDelegate.RemoveDynamic(this, &UHP_HogLikeBuildableAttackComponent::OnCreatureDied);
		}
	}

	StopSiegeLoop();
	Super::EndPlay(EndPlayReason);
}

void UHP_HogLikeBuildableAttackComponent::OnCreatureDied(AActor* DeadActor)
{
	StopSiegeLoop();
}

void UHP_HogLikeBuildableAttackComponent::StopSiegeLoop()
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SiegeTimerHandle);
	}

	// On a lancé la charge nous-mêmes, sans passer par AFGCreatureController::SetCurrentAction :
	// le controller ne la connaît donc pas et ne la nettoiera pas à la mort. Or une UFGAction est
	// un FTickableGameObject -> laissée en cours, elle continue de ticker sur une créature morte.
	if (UFGCreatureActionCharge* Charge = CachedChargeAction.Get())
	{
		if (Charge->IsActionExecuting())
		{
			Charge->CancelAction();
		}
	}
	CachedChargeAction = nullptr;

	CurrentTarget = nullptr;
}

void UHP_HogLikeBuildableAttackComponent::UpdateSiege()
{
	AActor* Owner = GetOwner();
	UWorld* World = GetWorld();
	if (!Owner || !World)
	{
		return;
	}

	// Filet de sécurité si le delegate de mort n'a pas pu être branché : on ne pilote JAMAIS un mort.
	AFGCreature* Creature = Cast<AFGCreature>(Owner);
	if (!Creature || !Creature->IsAliveAndWell())
	{
		StopSiegeLoop();
		return;
	}

	// RÉ-ASSERTION, et pas seulement au spawn. Une créature d'assaut n'a pas de spawner : le jeu la
	// considère comme ORPHELINE et arme un timer pour la tuer. On ne sait pas QUAND il l'arme (le
	// stub SML de `AFGCreature` est vide), donc un unique désamorçage au spawn pourrait arriver trop
	// tôt — et la créature disparaîtrait quelques secondes plus tard sans rien laisser à lire.
	// L'appel est idempotent et bon marché ; le refaire ici coûte moins qu'un assaut qui s'évapore.
	AHP_Creature::EnsurePersistent(Creature);

	AFGCreatureController* Controller = EnsureController();
	if (!Controller)
	{
		return; // pas encore possédé : on réessaiera au prochain tick
	}

	// Coupe le Behavior Tree FG, DÉFINITIVEMENT. `StopLogic` seul ne survit pas à l'aggro : un
	// coup du joueur fait redémarrer la logique, et le BT relancé re-cible le joueur — ou pire,
	// exécute des actions au controller périmé (crash vécu 2026-08-08). Un brain détruit ne
	// redémarre pas : `RestartLogic` sans brain est un no-op.
	if (!bBrainStopped)
	{
		if (UBrainComponent* Brain = Controller->GetBrainComponent())
		{
			Brain->StopLogic(TEXT("HP_Siege"));
			Brain->DestroyComponent();
		}
		bBrainStopped = true;
	}

	// Prise en main de l'orientation, une seule fois : sans ça le modèle garde le regard hérité
	// du controller et se déplace en crabe pendant l'orbite.
	if (!bRotationConfigured)
	{
		bRotationConfigured = true;

		// Aucun focus : personne ne force le regard vers un acteur.
		Controller->ClearFocus(EAIFocusPriority::Gameplay);

		if (UCharacterMovementComponent* Movement = Creature->GetCharacterMovement())
		{
			if (bOrientToMovement)
			{
				Movement->bOrientRotationToMovement = true;      // le modèle suit sa trajectoire
				Movement->bUseControllerDesiredRotation = false; // ...et non la rotation du controller
				Movement->RotationRate = FRotator(0.f, SiegeRotationRate, 0.f);
			}
		}
	}
	const FVector OwnerLoc = Owner->GetActorLocation();
	const float Now = World->GetTimeSeconds();

	// Garde la cible tant qu'elle est valable ; sinon cherche le bâtiment suivant.
	// La cible n'est PAS lâchée parce qu'elle est loin : une fois engagée, la créature va au bout
	// (sinon, cible détruite + rien à 15 m = créature plantée sur les ruines).
	// Purge de la liste noire : une cible abandonnée redevient attaquable au bout d'un moment.
	IgnoredTargets.RemoveAll([Now](const FIgnoredTarget& Ignored)
	{
		return !Ignored.Building.IsValid() || Now >= Ignored.Until;
	});

	AActor* Target = CurrentTarget.Get();
	if (!IsValidTarget(Target))
	{
		Target = nullptr;
		CurrentTarget = nullptr;
	}

	// ON ABANDONNE UNE CIBLE QUI NE CÈDE PAS. Peu importe pourquoi — hors de portée réelle,
	// derrière un mur, pathfinding qui n'aboutit pas : si aucun coup n'a porté depuis
	// GiveUpTimeout, s'acharner ne mène nulle part. C'était le symptôme numéro un : une créature
	// qui mime un assaut pour l'éternité sur le bâtiment qu'elle ne peut pas toucher.
	if (Target && GiveUpTimeout > 0.f && (Now - LastHitOnTargetTime) >= GiveUpTimeout)
	{
		GiveUpOnTarget(Now);
		Target = nullptr;
	}

	// RÉÉVALUATION PÉRIODIQUE. Une cible prise une fois pour toutes ignorait tout ce que le joueur
	// pose PENDANT l'assaut — il pouvait rebâtir sous le nez de la horde sans être inquiété. On se
	// repose donc la question, mais on ne change que pour nettement mieux (RetargetImprovement),
	// sinon deux bâtiments équidistants se voleraient la créature à chaque tour.
	if (Target && RetargetInterval > 0.f && (Now - LastRetargetTime) >= RetargetInterval)
	{
		LastRetargetTime = Now;

		if (AActor* Candidate = FindNearestBuildingWithin(TargetSearchRadius))
		{
			if (Candidate != Target
				&& GetDistanceToTarget(Candidate, OwnerLoc) < GetDistanceToTarget(Target, OwnerLoc) * RetargetImprovement)
			{
				Target = nullptr;
				CurrentTarget = nullptr;
			}
		}
	}

	if (!Target)
	{
		Target = FindNearestBuildingWithin(TargetSearchRadius);
		CurrentTarget = Target;

		// La destination de marche suit la nouvelle cible : la marche de repli ne doit jamais
		// renvoyer vers un bâtiment déjà détruit.
		if (Target)
		{
			MarchTarget = Target->GetActorLocation();
			bHasMarchTarget = true;

			// Le chrono d'enlisement repart de zéro : il mesure « depuis quand je n'obtiens rien
			// sur CETTE cible », pas depuis quand la créature existe.
			TargetAcquiredTime = Now;
			LastHitOnTargetTime = Now;
			SetPhase(EHPSiegePhase::Approach, Now);
		}
	}

	// --- On a une cible : coup au contact + chorégraphie de combat ---
	if (Target)
	{
		// Le coup porte dès qu'on est au contact, quelle que soit la phase (approche/cercle/charge) :
		// c'est l'impact de la charge comme le grignotage au corps à corps.
		if (GetDistanceToTarget(Target, OwnerLoc) <= AttackRange && Now - LastAttackTime >= AttackInterval)
		{
			LastAttackTime = Now;

			// Le coup a porté : la cible cède, on n'est pas enlisé.
			LastHitOnTargetTime = Now;

			UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Target);
			if (Health && Health->ApplyDamage(AttackDamage))
			{
				// HORS SERVICE, et non détruit (#41) : le bâtiment reste là. Il n'y a simplement
				// plus rien à lui casser, donc la créature passe au suivant — `IsValidTarget`
				// écarte déjà les bâtiments à 0 %, elle ne le reprendra pas au prochain tour.
				CurrentTarget = nullptr;
				SetPhase(EHPSiegePhase::Approach, Now);
				return;
			}
		}

		// NB : pas de SetAggroForTarget/SetCurrentTarget ici. Testé : l'aggro sur un AFGBuildable
		// est remise à 0 par le controller (le filtre de perception ne retient que des cibles
		// "vivantes"), donc la charge native refuse de partir (CanPerformAction=0). En prime,
		// SetCurrentTarget fixe le FOCUS sur la cible -> la créature regarde le bâtiment en
		// permanence et se déplace en crabe. On garde donc notre pilotage.

		UpdateCombat(Creature, Controller, Target, OwnerLoc, Now);
		return;
	}

	// --- Aucune construction en travers : on marche vers la destination ---
	ApplyMoveSpeed(Creature, EMoveSpeed::MS_Run);

	if (!bHasMarchTarget || FVector::Dist(OwnerLoc, MarchTarget) <= ReachedRadius)
	{
		Controller->StopMovement();

		// PLUS RIEN A CASSER, ET ON EST ARRIVE : la creature REND LA MAIN au jeu.
		//
		// Avant, elle restait plantee sur les ruines pour toujours : on avait coupe son Behavior
		// Tree pour l'empecher de re-cibler le joueur pendant l'assaut, et personne ne le
		// relancait. Une horde qui a tout detruit et qui ignore le joueur plante a cote d'elle
		// est le pire des deux mondes.
		//
		// La priorite « batiments d'abord, joueur ensuite » sort donc naturellement de la
		// sequence : notre logique tant qu'il reste une cible, l'IA vanilla apres — laquelle
		// sait deja chasser, errer et rentrer. On ne melange pas les deux controleurs en
		// permanence (ils se disputeraient le mouvement a chaque tick), on PASSE LE RELAIS.
		ReleaseToVanillaAI(Controller);
		return;
	}
	else
	{
		Controller->MoveToLocation(MarchTarget, AcceptanceRadius, /*bStopOnOverlap=*/true, /*bUsePathfinding=*/true, /*bProjectDestinationToNavigation=*/true);
	}
}

void UHP_HogLikeBuildableAttackComponent::ReleaseToVanillaAI(AFGCreatureController* Controller)
{
	// Notre boucle s'arrete d'abord : sans ca elle reprendrait la main au tick suivant et on
	// alternerait entre les deux IA.
	StopSiegeLoop();

	// Le brain du controller de siège a été DÉTRUIT (anti-redémarrage) : rendre la créature au
	// vanilla, c'est un controller TOUT NEUF avec son BT d'usine — pas un RestartLogic sur un
	// brain qui n'existe plus.
	if (AFGCreature* Creature = Cast<AFGCreature>(GetOwner()))
	{
		if (Controller)
		{
			Controller->UnPossess();
			Controller->Destroy();
		}
		Creature->SpawnDefaultController();
		ReinitializeCreatureActions(Creature, Creature->GetController());
	}
	bBrainStopped = false;

	// Le composant a fini son travail : il se retire. La creature redevient une creature du jeu,
	// et plus rien de HostilePlanet ne tourne dessus.
	DestroyComponent();
}

int32 UHP_HogLikeBuildableAttackComponent::GetTargetPriority(const AActor* Building)
{
	if (!IsValid(Building))
	{
		return -1;
	}

	// ⚠️ L'ORDRE DES TESTS EST LE CŒUR DE CETTE FONCTION. Dans la hierarchie du jeu,
	// AFGBuildableGenerator et AFGBuildableTradingPost heritent tous deux d'AFGBuildableFactory :
	// tester « est-ce une usine ? » en premier attraperait les generateurs ET le HUB, et toute la
	// priorite s'effondrerait sans qu'aucun test ne casse. Du plus specifique au plus general.

	// JAMAIS. Le HUB est le point de reprise du joueur.
	if (Building->IsA<AFGBuildableTradingPost>() || Building->IsA<AFGBuildableHubTerminal>())
	{
		return -1;
	}

	// JAMAIS. Convoyeurs, ascenseurs, tuyaux : payer un kit pour un bout de tapis transformerait
	// la reparation en taxe. Un raid doit couter une decision, pas une corvee de plomberie.
	if (Building->IsA<AFGBuildableConveyorBase>() || Building->IsA<AFGBuildablePipeBase>())
	{
		return -1;
	}

	// 1. LES GENERATEURS EN SECOND (priorite 1) — ils sont tres tentants et c'est justement le
	//    piege : une centrale coupee crée une boucle rétroactive penible a relancer.
	if (Building->IsA<AFGBuildableGenerator>())
	{
		return 1;
	}

	// 0. LA PRODUCTION D'ABORD. Constructeurs, assembleuses, raffineries, mineurs, pompes : leur
	//    perte se lit immediatement sur les compteurs et se repare sans rien redemarrer.
	if (Building->IsA<AFGBuildableFactory>())
	{
		return 0;
	}

	// 2. LE RESTE (fondations, murs, piliers) : cible de dernier recours, pour qu'une horde arrivee
	//    dans une base entierement faite de structures ait quand meme quelque chose a faire.
	return 2;
}

float UHP_HogLikeBuildableAttackComponent::GetDistanceToTarget(const AActor* Target, const FVector& From)
{
	if (!IsValid(Target))
	{
		return TNumericLimits<float>::Max();
	}

	FVector Origin = FVector::ZeroVector;
	FVector Extent = FVector::ZeroVector;
	Target->GetActorBounds(/*bOnlyCollidingComponents=*/true, Origin, Extent);

	// Un batiment dont les meshes passent par un proxy instancie peut n'avoir aucun volume
	// mesurable ici. Dans ce cas on retombe sur le centre : c'est l'ancien comportement, donc au
	// pire on ne fait pas moins bien qu'avant.
	if (Extent.IsNearlyZero())
	{
		return FVector::Dist(From, Target->GetActorLocation());
	}

	const FBox Box(Origin - Extent, Origin + Extent);
	return FMath::Sqrt(Box.ComputeSquaredDistanceToPoint(From));
}

bool UHP_HogLikeBuildableAttackComponent::IsIgnored(const AActor* Building) const
{
	for (const FIgnoredTarget& Ignored : IgnoredTargets)
	{
		if (Ignored.Building.Get() == Building)
		{
			return true;
		}
	}
	return false;
}

void UHP_HogLikeBuildableAttackComponent::GiveUpOnTarget(float Now)
{
	AActor* Target = CurrentTarget.Get();
	if (!Target)
	{
		return;
	}

	FIgnoredTarget Ignored;
	Ignored.Building = Target;
	Ignored.Until = Now + FMath::Max(GiveUpCooldown, 0.f);
	IgnoredTargets.Add(Ignored);

	CurrentTarget = nullptr;
	SetPhase(EHPSiegePhase::Approach, Now);
}

AActor* UHP_HogLikeBuildableAttackComponent::FindNearestBuildingWithin(float MaxRange) const
{
	UWorld* World = GetWorld();
	AActor* Owner = GetOwner();
	if (!World || !Owner)
	{
		return nullptr;
	}

	AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
	if (!BuildableSub)
	{
		return nullptr;
	}

	const FVector Origin = Owner->GetActorLocation();
	const float MaxRangeSq = (MaxRange > 0.f) ? (MaxRange * MaxRange) : TNumericLimits<float>::Max();

	// PRIORITE D'ABORD, DISTANCE ENSUITE (#47). Une horde qui prend « le plus proche » s'arrete au
	// premier bout de tapis rencontre ; elle doit traverser la base pour aller casser ce qui
	// compte. La distance ne departage donc que les cibles de MEME rang.
	AActor* Best = nullptr;
	int32 BestPriority = TNumericLimits<int32>::Max();
	float BestDistSq = TNumericLimits<float>::Max();

	for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
	{
		if (!IsValidTarget(Buildable) || IsIgnored(Buildable))
		{
			continue;
		}

		const int32 Priority = GetTargetPriority(Buildable);
		if (Priority < 0 || Priority > BestPriority)
		{
			continue; // jamais attaquable, ou moins interessant que ce qu'on tient deja
		}

		// Distance a la SURFACE, comme partout ailleurs : sinon la « plus proche » serait la plus
		// proche par son centre, ce qui designe une petite boite lointaine plutot que le mur de
		// l'usine contre lequel la creature est appuyee.
		const float Distance = GetDistanceToTarget(Buildable, Origin);
		const float DistSq = Distance * Distance;

		if (DistSq > MaxRangeSq)
		{
			continue;
		}

		if (Priority < BestPriority || DistSq < BestDistSq)
		{
			BestPriority = Priority;
			BestDistSq = DistSq;
			Best = Buildable;
		}
	}

	return Best;
}

bool UHP_HogLikeBuildableAttackComponent::IsValidTarget(AActor* Building)
{
	// Le dismantle n'est pas instantané : un bâtiment mort peut encore figurer dans la liste du
	// FGBuildableSubsystem pendant un tick. Sans ce filtre, la créature s'acharne sur un cadavre.
	if (!IsValid(Building) || Building->IsActorBeingDestroyed())
	{
		return false;
	}

	// LES NIDS NE SONT PAS DES CIBLES. Un nid est un AFGBuildable comme un autre du point de vue
	// du jeu : les creatures qui viennent d'en sortir le trouvaient donc comme « batiment le plus
	// proche » — elles apparaissent dessus — et le demolissaient dans la foulee. Symptome vecu :
	// « les nids disparaissent quand ils font spawner des mobs ».
	//
	// Le filtre est ici, dans la validite de cible, et pas dans la recherche : c'est le seul
	// endroit par lequel passent TOUS les chemins (cible initiale, re-ciblage apres destruction,
	// batiment croise en route).
	if (Building->IsA<AHP_BuildableNest>())
	{
		return false;
	}

	// UN BATIMENT DEJA HORS SERVICE N'EST PLUS UNE CIBLE. Depuis #41 il ne disparait plus : sans ce
	// test, la horde s'acharnerait indefiniment sur une carcasse a 0 % pendant que le reste de
	// l'usine tourne. On lit sans creer — sonder l'integrite ne doit pas attacher un composant a
	// chacun des batiments croises.
	if (const UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Building))
	{
		if (Health->IsBroken())
		{
			return false;
		}
	}

	return true;
}

AFGCreatureController* UHP_HogLikeBuildableAttackComponent::EnsureController()
{
	AFGCreature* Creature = Cast<AFGCreature>(GetOwner());
	if (!Creature || !Creature->IsAliveAndWell())
	{
		return nullptr; // jamais de (re)possession sur un cadavre
	}

	AFGCreatureController* Controller = Creature->GetCreatureController();
	if (!Controller)
	{
		// Possession pas encore faite (les acteurs spawnés au runtime ne sont pas toujours auto-possédés).
		Creature->SpawnDefaultController();
		Controller = Creature->GetCreatureController();
		if (!Controller)
		{
			Controller = Cast<AFGCreatureController>(Creature->GetController());
		}
	}

	// Les actions doivent suivre le controller COURANT — voir ReinitializeCreatureActions.
	if (Controller)
	{
		ReinitializeCreatureActions(Creature, Controller);
	}

	return Controller;
}

void UHP_HogLikeBuildableAttackComponent::ReinitializeCreatureActions(AFGCreature* Creature, AController* Controller)
{
	if (!IsValid(Creature) || !IsValid(Controller))
	{
		return;
	}

	for (UFGAction* Action : Creature->GetAllCreatureActions())
	{
		if (Action && Action->GetController() != Controller)
		{
			Action->InitializeAction(Controller, Creature);
		}
	}
}

void UHP_HogLikeBuildableAttackComponent::UpdateCombat(AFGCreature* Creature, AFGCreatureController* Controller, AActor* Target, const FVector& OwnerLoc, float Now)
{
	const FVector TargetLoc = Target->GetActorLocation();

	// Distance à la SURFACE pour toutes les DÉCISIONS (passer en cercle, charger, frapper) ; le
	// centre reste l'ancre GÉOMÉTRIQUE de l'orbite et de la charge. Confondre les deux revenait à
	// dire qu'une créature collée au mur d'une usine de 40 m en est encore à 20 m : elle restait
	// donc en phase Approche, à pousser contre la paroi, sans jamais passer au combat.
	const float Distance = GetDistanceToTarget(Target, OwnerLoc);

	// Comportement historique : on fonce droit au but, sans chorégraphie.
	if (!bUseCirclingBehavior)
	{
		ApplyMoveSpeed(Creature, Distance <= ChargeRadius ? EMoveSpeed::MS_Sprint : EMoveSpeed::MS_Run);
		if (Distance > AttackRange)
		{
			Controller->MoveToActor(Target, AcceptanceRadius);
		}
		return;
	}

	switch (Phase)
	{
	case EHPSiegePhase::Approach:
		ApplyMoveSpeed(Creature, EMoveSpeed::MS_Run);
		Controller->MoveToActor(Target, AcceptanceRadius);
		if (Distance <= ChargeRadius)
		{
			SetPhase(EHPSiegePhase::Circle, Now);
		}
		break;

	case EHPSiegePhase::Circle:
		// La cible s'est éloignée (bâtiment suivant, plus loin) -> on repart en approche.
		if (Distance > ChargeRadius * 1.5f)
		{
			SetPhase(EHPSiegePhase::Approach, Now);
			break;
		}
		ApplyMoveSpeed(Creature, EMoveSpeed::MS_Run);
		MoveAlongOrbit(Controller, OwnerLoc, TargetLoc);
		if (Now - PhaseStartTime >= CircleDuration)
		{
			SetPhase(EHPSiegePhase::Charge, Now);

			// Point de charge figé MAINTENANT, au-delà de la cible : on traverse en ligne droite
			// au lieu de re-viser (et donc de courber) à chaque boucle.
			FVector Direction = TargetLoc - OwnerLoc;
			Direction.Z = 0.f;
			if (!Direction.Normalize())
			{
				Direction = Creature->GetActorForwardVector();
			}
			ChargeDestination = TargetLoc + Direction * ChargeOvershoot;
		}
		break;

	case EHPSiegePhase::Charge:
	{
		// Charge NATIVE du jeu : elle pilote elle-même déplacement, vitesse et animation.
		if (UFGCreatureActionCharge* ChargeAction = GetChargeAction(Creature, Controller))
		{
			if (ChargeAction->IsActionExecuting())
			{
				break; // en cours : on la laisse se dérouler sans interférer
			}
			if (bChargeStarted)
			{
				SetPhase(EHPSiegePhase::Circle, Now); // charge terminée -> on retourne tourner
				break;
			}
			if (ChargeAction->CanPerformAction() && ChargeAction->ExecuteAction())
			{
				bChargeStarted = true;
				break;
			}
			// Indisponible (cooldown, pas de cible valide au sens du jeu...) -> repli ci-dessous.
		}

		// Repli maison : sprint RECTILIGNE vers le point figé au départ de la charge.
		// bUsePathfinding=false : avec le navmesh, la trajectoire suivait les coins et courbait.
		ApplyMoveSpeed(Creature, EMoveSpeed::MS_Sprint);
		Controller->MoveToLocation(ChargeDestination, AcceptanceRadius,
			/*bStopOnOverlap=*/true, /*bUsePathfinding=*/false, /*bProjectDestinationToNavigation=*/false);

		// Fin de charge : contact, point atteint, ou sécurité de durée.
		if (Distance <= AttackRange
			|| FVector::Dist(OwnerLoc, ChargeDestination) <= AcceptanceRadius
			|| Now - PhaseStartTime >= ChargeTimeout)
		{
			SetPhase(EHPSiegePhase::Circle, Now);
		}
		break;
	}
	}
}

FString UHP_HogLikeBuildableAttackComponent::GetDebugStatus()
{
	AFGCreature* Creature = Cast<AFGCreature>(GetOwner());
	if (!Creature)
	{
		return TEXT("owner non-creature");
	}

	const TCHAR* PhaseName = TEXT("?");
	switch (Phase)
	{
	case EHPSiegePhase::Approach: PhaseName = TEXT("Approche"); break;
	case EHPSiegePhase::Circle:   PhaseName = TEXT("Cercle");   break;
	case EHPSiegePhase::Charge:   PhaseName = TEXT("Charge");   break;
	}

	// La distance a la SURFACE et le temps depuis le dernier coup REUSSI : les deux chiffres qui
	// disent si la creature progresse ou si elle mime un assaut. Sans eux, « phase=Cercle » a
	// exactement la meme tete dans les deux cas.
	FString Progress = TEXT(" | pas de cible");
	if (AActor* Target = CurrentTarget.Get())
	{
		const UWorld* World = GetWorld();
		const float Now = World ? World->GetTimeSeconds() : 0.f;
		Progress = FString::Printf(TEXT(" | surface=%.0fcm (portee %.0f) | dernier coup il y a %.1fs (abandon a %.0fs)"),
			GetDistanceToTarget(Target, Creature->GetActorLocation()), AttackRange,
			Now - LastHitOnTargetTime, GiveUpTimeout);
	}

	FString Out = FString::Printf(TEXT("%s | phase=%s | cible=%s%s"),
		*Creature->GetName(),
		PhaseName,
		CurrentTarget.IsValid() ? *CurrentTarget->GetName() : TEXT("aucune"),
		*Progress);

	AFGCreatureController* Controller = Creature->GetCreatureController();

	// Le point clé : l'action Charge native est-elle trouvée, et acceptée ?
	if (UFGCreatureActionCharge* Charge = GetChargeAction(Creature, Controller))
	{
		Out += FString::Printf(TEXT(" | CHARGE trouvee: init=%d cd=%.1fs canPerform=%d executing=%d"),
			Charge->HasBeenInitialized() ? 1 : 0,
			Charge->GetRemainingCooldown(),
			Charge->CanPerformAction() ? 1 : 0,
			Charge->IsActionExecuting() ? 1 : 0);
	}
	else
	{
		Out += TEXT(" | CHARGE: aucune action native sur cette creature");
	}

	if (UCharacterMovementComponent* Movement = Creature->GetCharacterMovement())
	{
		const TCHAR* SpeedName = TEXT("?");
		switch (CurrentMoveSpeed)
		{
		case EMoveSpeed::MS_Undefined: SpeedName = TEXT("aucune"); break;
		case EMoveSpeed::MS_Walk:      SpeedName = TEXT("Walk");   break;
		case EMoveSpeed::MS_Run:       SpeedName = TEXT("Run");    break;
		case EMoveSpeed::MS_Sprint:    SpeedName = TEXT("Sprint"); break;
		}
		Out += FString::Printf(TEXT(" | allure=%s (%.0f cm/s)"), SpeedName, Movement->MaxWalkSpeed);
	}

	if (Controller && CurrentTarget.IsValid())
	{
		Out += FString::Printf(TEXT(" | aggro=%.0f"), Controller->GetAggroForTarget(CurrentTarget.Get()));
	}

	return Out;
}

void UHP_HogLikeBuildableAttackComponent::SetPhase(EHPSiegePhase NewPhase, float Now)
{
	Phase = NewPhase;
	PhaseStartTime = Now;
	bChargeStarted = false;
}

void UHP_HogLikeBuildableAttackComponent::MoveAlongOrbit(AFGCreatureController* Controller, const FVector& OwnerLoc, const FVector& TargetLoc)
{
	// Vecteur cible -> créature projeté au sol : c'est notre position angulaire sur l'orbite.
	FVector Radial = OwnerLoc - TargetLoc;
	Radial.Z = 0.f;
	if (!Radial.Normalize())
	{
		Radial = FVector::ForwardVector; // pile au centre : direction arbitraire
	}

	// On vise le point situé un pas angulaire plus loin sur le cercle -> mouvement tangentiel.
	const float Step = bOrbitClockwise ? -CircleAngleStep : CircleAngleStep;
	const FVector NextPoint = TargetLoc + Radial.RotateAngleAxis(Step, FVector::UpVector) * CircleRadius;

	Controller->MoveToLocation(NextPoint, AcceptanceRadius, /*bStopOnOverlap=*/true, /*bUsePathfinding=*/true, /*bProjectDestinationToNavigation=*/true);
}

UFGCreatureActionCharge* UHP_HogLikeBuildableAttackComponent::GetChargeAction(AFGCreature* Creature, AFGCreatureController* Controller)
{
	// Résolu une seule fois : nullptr est un résultat valide (créature sans charge -> repli).
	if (bChargeActionResolved)
	{
		return CachedChargeAction.Get();
	}
	bChargeActionResolved = true;

	if (!Creature)
	{
		return nullptr;
	}

	for (UFGAction* Action : Creature->GetAllCreatureActions())
	{
		if (UFGCreatureActionCharge* Charge = Cast<UFGCreatureActionCharge>(Action))
		{
			// L'action doit connaître son porteur ACTUEL : « déjà initialisée » ne suffit pas, le
			// controller d'origine a pu être détruit depuis (rétrogradation de forme).
			if (!Charge->HasBeenInitialized() || Charge->GetController() != Controller)
			{
				Charge->InitializeAction(Controller, Creature);
			}
			CachedChargeAction = Charge;
			return Charge;
		}
	}

	return nullptr;
}

void UHP_HogLikeBuildableAttackComponent::ApplyMoveSpeed(AFGCreature* Creature, EMoveSpeed DesiredSpeed)
{
	if (!Creature || CurrentMoveSpeed == DesiredSpeed)
	{
		return; // déjà à cette allure : SetMoveSpeed est une notif serveur, on ne la spamme pas
	}

	CurrentMoveSpeed = DesiredSpeed;

	// API du jeu : applique la vitesse configurée sur CETTE créature (mMoveSpeedData).
	Creature->SetMoveSpeed(DesiredSpeed);
}
