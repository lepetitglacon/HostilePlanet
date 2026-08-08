#include "Siege/HP_HogLikeBuildableAttackComponent.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Creature/FGCreature.h"
#include "Creature/FGAction.h"
#include "Creature/Actions/FGCreatureActionCharge.h"
#include "AI/FGCreatureController.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Engine/World.h"
#include "TimerManager.h"

UHP_HogLikeBuildableAttackComponent::UHP_HogLikeBuildableAttackComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UHP_HogLikeBuildableAttackComponent::BeginPlay()
{
	// Sens d'orbite tiré au hasard AVANT la boucle de la base : une horde ne tourne pas toute
	// dans le même sens.
	bOrbitClockwise = FMath::RandBool();

	Super::BeginPlay();
}

void UHP_HogLikeBuildableAttackComponent::OnTargetChanged(float Now)
{
	SetPhase(EHPSiegePhase::Approach, Now);
}

void UHP_HogLikeBuildableAttackComponent::StopAttackLoop()
{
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

	Super::StopAttackLoop();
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
