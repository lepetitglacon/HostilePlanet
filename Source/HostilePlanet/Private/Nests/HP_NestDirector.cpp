#include "Nests/HP_NestDirector.h"

#include "Nests/HP_BuildableNest.h"
#include "Debug/HP_DebugHud.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Subsystem/SubsystemActorManager.h"

AHP_NestDirector* AHP_NestDirector::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_NestDirector>();
		}
	}
	return nullptr;
}

void AHP_NestDirector::BeginPlay()
{
	Super::BeginPlay();

	if (!HasAuthority())
	{
		return;
	}

	const float Interval = FMath::Max(ArbitrateInterval, 0.5f);
	GetWorld()->GetTimerManager().SetTimer(
		ArbitrateTimerHandle, this, &AHP_NestDirector::Arbitrate,
		Interval, /*bLoop=*/true, /*FirstDelay=*/Interval);

	// Section HUD : sans elle, un joueur qui ne voit pas d'attaque ne peut pas distinguer
	// « aucun nid n'est prêt » de « le director les retient ». Deux situations opposées.
	FHP_DebugHud::RegisterSection(TEXT("director"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			if (!bEnabled)
			{
				Out.Add(TEXT("arbitrage COUPE (/nest director on)"));
				return;
			}

			const float Cooldown = GetCooldownRemaining();
			Out.Add(FString::Printf(TEXT("assauts en cours %d/%d  |  prochain dans %.0fs"),
				GetActiveAssaultCount(), MaxConcurrentAssaults, Cooldown));
		}));
}

void AHP_NestDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArbitrateTimerHandle);
	}
	FHP_DebugHud::UnregisterSection(TEXT("director"));

	Super::EndPlay(EndPlayReason);
}

void AHP_NestDirector::PruneAssaults()
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	ActiveAssaults.RemoveAll([this, Now](const FHP_ActiveAssault& Assault)
	{
		// Fenêtre de temps, et pas « toutes les créatures sont mortes ». Un assaut dont deux hogs
		// se sont perdus dans un canyon ne doit pas bloquer la carte pour toujours — et la durée
		// de vie d'une créature ne dit rien de l'état de l'attaque.
		return (Now - Assault.StartTime) >= AssaultWindow;
	});
}

int32 AHP_NestDirector::GetActiveAssaultCount() const
{
	return ActiveAssaults.Num();
}

float AHP_NestDirector::GetCooldownRemaining() const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0.f;
	}

	const float Elapsed = World->GetTimeSeconds() - LastAssaultTime;
	return FMath::Max(0.f, MinDelayBetweenAssaults - Elapsed);
}

void AHP_NestDirector::NotifyAssaultLaunched(AHP_BuildableNest* Nest, int32 CreaturesSent)
{
	const UWorld* World = GetWorld();
	if (!World || CreaturesSent <= 0)
	{
		return;
	}

	FHP_ActiveAssault Assault;
	Assault.Nest = Nest;
	Assault.StartTime = World->GetTimeSeconds();
	Assault.CreaturesSent = CreaturesSent;
	ActiveAssaults.Add(Assault);

	LastAssaultTime = Assault.StartTime;
}

void AHP_NestDirector::Arbitrate()
{
	if (!HasAuthority() || !bEnabled)
	{
		return;
	}

	PruneAssaults();

	if (ActiveAssaults.Num() >= MaxConcurrentAssaults || GetCooldownRemaining() > 0.f)
	{
		return;
	}

	// Candidats : les nids qui ont de quoi payer. On les trie par force DÉCROISSANTE — l'attaque
	// qui part est celle qui a le plus de sens, c'est-à-dire celle du nid que le joueur a le plus
	// nourri. Prendre « le premier prêt » ferait dépendre le choix de l'ordre des acteurs dans le
	// monde, c'est-à-dire de rien.
	TArray<AHP_BuildableNest*> Candidates;
	for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : AHP_BuildableNest::GetAllNests())
	{
		AHP_BuildableNest* Nest = Weak.Get();
		if (IsValid(Nest) && Nest->GetStrength() >= Nest->AttackThreshold)
		{
			Candidates.Add(Nest);
		}
	}

	if (Candidates.Num() == 0)
	{
		return;
	}

	Candidates.Sort([](const AHP_BuildableNest& A, const AHP_BuildableNest& B)
	{
		return A.GetStrength() > B.GetStrength();
	});

	// UN seul par tour d'arbitrage. Les autres gardent leur force et repasseront : ils ne perdent
	// rien à attendre, et c'est précisément ce qui étale les attaques dans le temps.
	for (AHP_BuildableNest* Nest : Candidates)
	{
		const int32 Sent = Nest->TryLaunchAssault(/*bForce=*/false);
		if (Sent > 0)
		{
			NotifyAssaultLaunched(Nest, Sent);
			return;
		}
		// Sent == 0 : rien à attaquer à portée de CE nid, ou plafond de créatures. On essaie le
		// suivant plutôt que d'abandonner le tour — sinon un nid isolé au milieu de nulle part
		// bloquerait indéfiniment tous les autres.
	}
}
