#include "Threat/HP_ThreatSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Subsystem/SubsystemActorManager.h"

#include "FGBuildableSubsystem.h"
#include "FGCircuitSubsystem.h"
#include "FGPowerCircuit.h"
#include "FGGameState.h"

AHP_ThreatSubsystem* AHP_ThreatSubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_ThreatSubsystem>();
		}
	}
	return nullptr;
}

void AHP_ThreatSubsystem::SetThreat(float NewThreat)
{
	// Un réglage manuel met le calcul auto en pause : la valeur forcée doit rester stable.
	bAutoCompute = false;
	ApplyThreat(NewThreat);
}

void AHP_ThreatSubsystem::AddThreat(float Delta)
{
	bAutoCompute = false;
	ApplyThreat(CurrentThreat + Delta);
}

void AHP_ThreatSubsystem::SetAutoCompute(bool bEnabled)
{
	bAutoCompute = bEnabled;
	if (bAutoCompute)
	{
		// Recalcule tout de suite pour ne pas attendre le prochain tick du timer.
		RecomputeThreat();
	}
}

void AHP_ThreatSubsystem::ApplyThreat(float NewThreat)
{
	const float Clamped = FMath::Clamp(NewThreat, 0.f, MaxThreat);
	if (FMath::IsNearlyEqual(Clamped, CurrentThreat))
	{
		return;
	}

	CurrentThreat = Clamped;
	OnThreatChanged.Broadcast(CurrentThreat);
}

FHPThreatBreakdown AHP_ThreatSubsystem::ComputeBreakdown() const
{
	FHPThreatBreakdown Out;

	UWorld* World = GetWorld();
	if (!World)
	{
		return Out;
	}

	// 1) Nombre de bâtiments placés.
	if (AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World))
	{
		Out.NumBuildings = BuildableSub->GetAllBuildablesRef().Num();
	}

	// 2) Conso électrique du réseau entier.
	//    Pas d'énumération publique des circuits -> on sonde les IDs séquentiels et on somme
	//    la conso de chaque UFGPowerCircuit trouvé. FindCircuit renvoie null pour un ID absent.
	if (AFGCircuitSubsystem* CircuitSub = AFGCircuitSubsystem::Get(World))
	{
		float TotalMW = 0.f;
		for (int32 CircuitId = 0; CircuitId <= MaxCircuitProbe; ++CircuitId)
		{
			if (UFGPowerCircuit* PowerCircuit = CircuitSub->FindCircuit<UFGPowerCircuit>(CircuitId))
			{
				FPowerCircuitStats Stats;
				PowerCircuit->GetStats(Stats);
				TotalMW += Stats.PowerConsumed;
			}
		}
		Out.PowerConsumedMW = TotalMW;
	}

	// 3) Durée de partie (secondes -> heures).
	if (AFGGameState* GameState = World->GetGameState<AFGGameState>())
	{
		Out.PlaytimeHours = GameState->GetTotalPlayDuration() / 3600.f;
	}

	// TODO(production, pollution) : pas d'API globale simple dans le jeu. À câbler plus tard
	// (proxy items/min via AFGStatisticsSubsystem, pollution via générateurs fossiles).

	// Contributions pondérées.
	Out.BuildingsContribution = Out.NumBuildings * WeightBuildings;
	Out.PowerContribution     = Out.PowerConsumedMW * WeightPowerMW;
	Out.PlaytimeContribution  = Out.PlaytimeHours * WeightPlaytimeHours;
	Out.Total = Out.BuildingsContribution + Out.PowerContribution + Out.PlaytimeContribution;

	return Out;
}

float AHP_ThreatSubsystem::GetThreatAtLocation(const FVector& Location) const
{
	// Modèle "Global + pression locale" : pas encore de pression locale (module Nids absent).
	return CurrentThreat;
}

void AHP_ThreatSubsystem::RecomputeThreat()
{
	if (!bAutoCompute)
	{
		return;
	}

	const FHPThreatBreakdown Breakdown = ComputeBreakdown();

	// Inertie : on ne saute pas directement sur la valeur cible. On monte vite, on descend lentement.
	const float Target = FMath::Clamp(Breakdown.Total, 0.f, MaxThreat);
	const float Delta = Target - CurrentThreat;
	const float Rate = (Delta >= 0.f) ? ThreatRiseRate : ThreatFallRate;
	const float MaxStep = Rate * RecomputeInterval;
	const float Stepped = CurrentThreat + FMath::Clamp(Delta, -MaxStep, MaxStep);

	ApplyThreat(Stepped);
}

void AHP_ThreatSubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Lance le recalcul périodique de l'empreinte.
	if (RecomputeInterval > 0.f)
	{
		GetWorld()->GetTimerManager().SetTimer(
			RecomputeTimerHandle, this, &AHP_ThreatSubsystem::RecomputeThreat,
			RecomputeInterval, /*bLoop=*/true, /*FirstDelay=*/RecomputeInterval);
	}
}

void AHP_ThreatSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecomputeTimerHandle);
	}
	Super::EndPlay(EndPlayReason);
}
