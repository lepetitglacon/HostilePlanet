#include "Nests/HP_NestDirector.h"

#include "Nests/HP_BuildableNest.h"
#include "Debug/HP_DebugHud.h"
#include "Nests/HP_CreatureSpawner.h"
#include "Creature/FGCreatureSpawner.h"

#include "Components/LineBatchComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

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
		World->GetTimerManager().ClearTimer(NestDebugTimerHandle);
	}
	ClearNestDebugLines(); // traits persistants : sans ca ils survivraient au monde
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

void AHP_NestDirector::SetNestDebugDraw(bool bShow)
{
	// Parametre nomme bShow et non bEnabled : le director a DEJA un membre bEnabled (l'arbitrage).
	// Deux choses differentes qui portent le meme nom finissent par etre confondues.
	bNestDebugDraw = bShow;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!bNestDebugDraw)
	{
		World->GetTimerManager().ClearTimer(NestDebugTimerHandle);
		ClearNestDebugLines();
		bNestDebugHasDrawn = false;
		return;
	}

	bNestDebugHasDrawn = false;
	NestDebugTick();

	// Timer de VERIFICATION, pas de dessin : les traits sont persistants, et un nid ne bouge pas.
	// On ne repose le calque que si le joueur s'est deplace — sinon rien ne change a l'ecran.
	World->GetTimerManager().SetTimer(
		NestDebugTimerHandle, this, &AHP_NestDirector::NestDebugTick,
		0.25f, /*bLoop=*/true);
}

void AHP_NestDirector::ClearNestDebugLines()
{
	if (UWorld* World = GetWorld())
	{
		if (ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
		{
			Batcher->ClearBatch(NestDebugBatchId);
		}
	}
}

void AHP_NestDirector::NestDebugTick()
{
	UWorld* World = GetWorld();
	if (!World || !bNestDebugDraw)
	{
		return;
	}

	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Pawn)
	{
		return;
	}

	const FVector ViewLocation = Pawn->GetActorLocation();

	// Seuil de 20 m : assez large pour ne pas repeindre en marchant, assez fin pour que les nids
	// qui entrent dans la portee apparaissent avant qu'on soit dessus.
	if (bNestDebugHasDrawn && FVector::DistSquared(ViewLocation, NestDebugLastLocation) < FMath::Square(2000.f))
	{
		return;
	}

	DrawNestDebug(ViewLocation);
}

void AHP_NestDirector::DrawNestDebug(const FVector& ViewLocation)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Batcher PERSISTANT + LifeTime 0 : on pose une fois, ca reste. Meme raison que le calque de
	// la grille — pas de reemission par seconde, pas de clignotement a compenser. Et surtout PAS
	// DrawDebugBox, compile en neant en Shipping.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
	if (!Batcher)
	{
		return;
	}

	Batcher->ClearBatch(NestDebugBatchId);

	const float RangeSq = FMath::Square(FMath::Max(DebugDrawRange, 100.f));
	constexpr float Life = 0.f;
	constexpr float Thickness = 6.f;

	// 1) Les nids du mod : couleur = jauge de force (vert -> rouge), la meme grammaire que le
	//    calque de la grille. On lit donc "ce nid est charge" sans ouvrir le HUD.
	for (const TWeakObjectPtr<AHP_BuildableNest>& Weak : AHP_BuildableNest::GetAllNests())
	{
		const AHP_BuildableNest* Nest = Weak.Get();
		if (!IsValid(Nest))
		{
			continue;
		}

		const FVector Location = Nest->GetActorLocation();
		if (FVector::DistSquared(Location, ViewLocation) > RangeSq)
		{
			continue;
		}

		const float T = Nest->GetStrengthFraction();
		const FLinearColor Color = (T < 0.5f)
			? FMath::Lerp(FLinearColor::Green, FLinearColor::Yellow, T * 2.f)
			: FMath::Lerp(FLinearColor::Yellow, FLinearColor::Red, (T - 0.5f) * 2.f);

		Batcher->DrawBox(Location + FVector(0.f, 0.f, DebugNestBoxExtent.Z),
			DebugNestBoxExtent, Color, Life, SDPG_World, Thickness, NestDebugBatchId);

		// Mat vertical : un nid au fond d'un canyon est invisible depuis une falaise. Le mat, non.
		Batcher->DrawLine(Location, Location + FVector(0.f, 0.f, DebugMastHeight),
			Color, SDPG_World, Thickness, Life, NestDebugBatchId);

		// Cercle de territoire : c'est LUI qui dit ou le nid se nourrit (#32), et c'est
		// l'information qu'on cherche quand on juge un placement.
		Batcher->DrawCircle(Location, FVector::ForwardVector, FVector::RightVector,
			Color, Nest->TerritoryRadius, 32, SDPG_World, NestDebugBatchId);
	}

	// 2) Les spawners VANILLA, en bleu terne : ce sont les ancres candidates de #31. Les voir sur
	//    le terrain vaut mieux qu'un compte dans le chat pour juger d'une densite.
	const FLinearColor SpawnerColor(0.2f, 0.6f, 1.f);
	for (TActorIterator<AFGCreatureSpawner> It(World); It; ++It)
	{
		const AFGCreatureSpawner* Spawner = *It;
		if (!IsValid(Spawner) || Spawner->IsA<AHP_CreatureSpawner>())
		{
			continue; // les notres sont deja dessines via leur nid
		}

		const FVector Location = Spawner->GetActorLocation();
		if (FVector::DistSquared(Location, ViewLocation) > RangeSq)
		{
			continue;
		}

		Batcher->DrawBox(Location + FVector(0.f, 0.f, DebugSpawnerBoxExtent.Z),
			DebugSpawnerBoxExtent, SpawnerColor, Life, SDPG_World, Thickness * 0.6f, NestDebugBatchId);
		Batcher->DrawLine(Location, Location + FVector(0.f, 0.f, DebugMastHeight * 0.5f),
			SpawnerColor, SDPG_World, Thickness * 0.6f, Life, NestDebugBatchId);
	}

	NestDebugLastLocation = ViewLocation;
	bNestDebugHasDrawn = true;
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
