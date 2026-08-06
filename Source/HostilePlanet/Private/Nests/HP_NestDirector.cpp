#include "Nests/HP_NestDirector.h"

#include "Nests/HP_NestComponent.h"
#include "Debug/HP_DebugHud.h"
#include "Nests/HP_CreatureSpawner.h"
#include "Creature/FGCreatureSpawner.h"
#include "FGCreatureSubsystem.h"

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

	// Tourniquet d'accumulation : UN timer pour tous les nids, et non un timer par nid. A
	// plusieurs centaines de nids promus, la seconde solution ferait des centaines de reveils par
	// seconde pour faire avancer des jauges qui bougent de 0,02 par seconde.
	LastAccumulateTime = GetWorld()->GetTimeSeconds();
	GetWorld()->GetTimerManager().SetTimer(
		AccumulateTimerHandle, this, &AHP_NestDirector::AccumulateTick,
		0.25f, /*bLoop=*/true);

	// Promotion des spawners de la carte, repetee : le world partition charge les cellules au fil
	// des deplacements, donc de nouveaux spawners apparaissent en memoire tout au long de la partie.
	GetWorld()->GetTimerManager().SetTimer(
		PromoteTimerHandle, this, &AHP_NestDirector::PromoteWorldSpawners,
		5.f, /*bLoop=*/true, /*FirstDelay=*/2.f);

	// Section HUD : sans elle, un joueur qui ne voit pas d'attaque ne peut pas distinguer
	// « aucun nid n'est prêt » de « le director les retient ». Deux situations opposées.
	// ⚠️ CE FOURNISSEUR EST APPELE A CHAQUE FRAME (c'est un attribut Slate). Il doit donc etre
	// BON MARCHE. Avec 86 nids, reconstruire et TRIER la liste 60 fois par seconde pour afficher
	// quatre lignes coutait plus cher que tout le reste du systeme de nids reuni. On recalcule
	// donc a 4 Hz et on ressert le texte entre-temps : l'oeil ne fait pas la difference, le
	// profileur si.
	FHP_DebugHud::RegisterSection(TEXT("nests"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			const UWorld* World = GetWorld();
			const float Now = World ? World->GetTimeSeconds() : 0.f;

			if (Now - NestHudCacheTime < 0.25f && NestHudCache.Num() > 0)
			{
				Out.Append(NestHudCache);
				return;
			}

			NestHudCacheTime = Now;
			NestHudCache.Reset();

			if (!bEnabled)
			{
				NestHudCache.Add(TEXT("arbitrage COUPE (/nest director on)"));
			}
			else
			{
				NestHudCache.Add(FString::Printf(TEXT("assauts en cours %d/%d  |  prochain dans %.0fs"),
					GetActiveAssaultCount(), MaxConcurrentAssaults, GetCooldownRemaining()));
			}

			NestHudCache.Add(FString::Printf(TEXT("nids %d  (dont %d promus depuis la carte)"),
				UHP_NestComponent::GetAll().Num(), PromotedCount));

			const APawn* Pawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
			if (!Pawn)
			{
				Out.Append(NestHudCache);
				return;
			}

			const FVector PlayerLocation = Pawn->GetActorLocation();

			// On ne trie PAS les 86 nids pour en montrer 4 : une simple selection des N plus
			// proches en un passage suffit, et evite l'allocation d'un tableau complet.
			constexpr int32 MaxLines = 4;
			TArray<UHP_NestComponent*> Nearest;
			TArray<float> NearestDistSq;
			Nearest.Reserve(MaxLines);
			NearestDistSq.Reserve(MaxLines);

			for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
			{
				UHP_NestComponent* Nest = Weak.Get();
				if (!IsValid(Nest))
				{
					continue;
				}

				const float DistSq = FVector::DistSquared(PlayerLocation, Nest->GetNestLocation());
				int32 Slot = Nearest.Num();
				while (Slot > 0 && NearestDistSq[Slot - 1] > DistSq)
				{
					--Slot;
				}
				if (Slot >= MaxLines)
				{
					continue;
				}

				Nearest.Insert(Nest, Slot);
				NearestDistSq.Insert(DistSq, Slot);
				if (Nearest.Num() > MaxLines)
				{
					Nearest.Pop(EAllowShrinking::No);
					NearestDistSq.Pop(EAllowShrinking::No);
				}
			}

			for (int32 Index = 0; Index < Nearest.Num(); ++Index)
			{
				const UHP_NestComponent* Nest = Nearest[Index];
				const int32 Filled = FMath::RoundToInt(Nest->GetStrengthFraction() * 10.f);
				const FString Bar = FString::ChrN(Filled, TEXT('#')) + FString::ChrN(10 - Filled, TEXT('-'));

				NestHudCache.Add(FString::Printf(TEXT("  %s %5.1f/%.0f %+.3f/s (menace %.1f) %dmob %-7s %5.0fm%s"),
					*Bar, Nest->Strength, Nest->MaxStrength,
					Nest->LastGainPerSecond, Nest->LastThreatSample,
					Nest->GetAliveCreatureCount(),
					*UHP_NestComponent::FactionToString(Nest->Faction),
					FMath::Sqrt(NearestDistSq[Index]) / 100.f,
					Nest->IsInTerritory(PlayerLocation) ? TEXT(" <- chez lui") : TEXT("")));
			}

			Out.Append(NestHudCache);
		}));
}

void AHP_NestDirector::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(ArbitrateTimerHandle);
		World->GetTimerManager().ClearTimer(AccumulateTimerHandle);
		World->GetTimerManager().ClearTimer(PromoteTimerHandle);
		World->GetTimerManager().ClearTimer(NestDebugTimerHandle);
	}
	ClearNestDebugLines(); // traits persistants : sans ca ils survivraient au monde
	FHP_DebugHud::UnregisterSection(TEXT("nests"));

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

void AHP_NestDirector::NotifyAssaultLaunched(UHP_NestComponent* Nest, int32 CreaturesSent)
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

void AHP_NestDirector::PromoteWorldSpawners()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || !bPromoteWorldSpawners)
	{
		return;
	}

	// ON LIT LE REGISTRE DU JEU, on ne parcourt plus le monde. `TActorIterator` visite TOUS les
	// acteurs pour n'en retenir qu'une poignee : sur une carte avec une usine, c'est des dizaines
	// de milliers d'acteurs balayes toutes les 5 secondes, et ca se sent. AFGCreatureSubsystem
	// tient deja la liste des spawners — c'est son travail.
	AFGCreatureSubsystem* CreatureSubsystem = AFGCreatureSubsystem::Get(World);
	if (!CreatureSubsystem)
	{
		return;
	}

	int32 Promoted = 0;
	for (const FSpawnerInfo& Info : CreatureSubsystem->GetAllSpawners())
	{
		AFGCreatureSpawner* Spawner = Info.Spawner;
		if (!IsValid(Spawner) || Spawner->IsA<AHP_CreatureSpawner>())
		{
			continue; // les spawners du mod appartiennent deja a un nid
		}
		if (Spawner->FindComponentByClass<UHP_NestComponent>())
		{
			continue; // deja promu
		}

		// LE FILTRE QUI COMPTE : seuls les spawners de creatures HOSTILES deviennent des nids.
		// Le scan de la carte a montre des spawners de SpaceGiraffe, SpaceRabbit et
		// NonFlyingBird — sans ce test, des girafes partiraient en raid sur l'usine du joueur.
		if (!UHP_NestComponent::IsHostileCreatureClass(Spawner->GetCreatureToSpawn()))
		{
			continue;
		}

		if (UHP_NestComponent::FindOrAdd(Spawner))
		{
			++Promoted;
		}
	}

	if (Promoted > 0)
	{
		PromotedCount += Promoted;
	}
}

void AHP_NestDirector::AccumulateTick()
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority())
	{
		return;
	}

	const float Now = World->GetTimeSeconds();
	const float Elapsed = Now - LastAccumulateTime;
	LastAccumulateTime = Now;

	const TArray<TWeakObjectPtr<UHP_NestComponent>>& Nests = UHP_NestComponent::GetAll();
	if (Nests.Num() == 0)
	{
		return;
	}

	// Combien de nids on traite ce tour. Le tourniquet parcourt le registre en boucle : chaque
	// nid est donc servi toutes les (Nombre / NestsPerSecond) secondes.
	const int32 Budget = FMath::Clamp(FMath::CeilToInt(NestsPerSecond * Elapsed), 1, Nests.Num());

	// Le DeltaSeconds passe a chaque nid est le temps ecoule depuis SON dernier passage, pas
	// depuis le dernier tick : un nid servi toutes les 10 s doit gagner 10 s de force, sinon la
	// vitesse d'accumulation dependrait du nombre de nids sur la carte — une usine identique se
	// ferait attaquer plus lentement simplement parce que le joueur a explore plus loin.
	const float PerNestDelta = (NestsPerSecond > 0.f) ? (Nests.Num() / NestsPerSecond) : Elapsed;

	for (int32 i = 0; i < Budget; ++i)
	{
		if (Nests.Num() == 0)
		{
			break;
		}
		AccumulateCursor = (AccumulateCursor + 1) % Nests.Num();
		if (UHP_NestComponent* Nest = Nests[AccumulateCursor].Get())
		{
			Nest->AccumulateStrength(PerNestDelta);
		}
	}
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
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		const UHP_NestComponent* Nest = Weak.Get();
		if (!IsValid(Nest))
		{
			continue;
		}

		const FVector Location = Nest->GetNestLocation();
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

	// 2) Les spawners de la carte NON promus (faune passive) en bleu terne : ceux qui sont promus
	//    sont deja dessines ci-dessus, avec leur jauge. La difference de couleur dit donc
	//    directement lesquels sont devenus des nids et lesquels resteront de la faune.
	const FLinearColor SpawnerColor(0.2f, 0.6f, 1.f);
	for (TActorIterator<AFGCreatureSpawner> It(World); It; ++It)
	{
		const AFGCreatureSpawner* Spawner = *It;
		if (!IsValid(Spawner) || Spawner->FindComponentByClass<UHP_NestComponent>())
		{
			continue; // promu : deja dessine plus haut, avec sa jauge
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

	// Candidats : les nids qui ont de quoi payer ET qui ont quelque chose a attaquer.
	//
	// LE TRI EST FAIT SUR L'OPPORTUNITE, pas sur la force. Trier par force seule marchait tant que
	// les nids etaient rares et inegaux ; avec 86 nids qui plafonnent tous a 100, « le plus fort »
	// devient une egalite generalisee, donc un ordre arbitraire — et le nid tire au sort n'a le
	// plus souvent rien a portee. Resultat vecu : des assauts qui ne partent jamais vers la base.
	//
	// L'opportunite, c'est le score que le nid calcule deja pour choisir sa cible : empreinte de
	// la cellule visee divisee par la distance. Trier dessus revient exactement a ce qu'il faut —
	// « le nid le mieux place par rapport a la zone la plus habitee attaque en premier ».
	struct FCandidate
	{
		UHP_NestComponent* Nest = nullptr;
		float Score = 0.f;
	};

	TArray<FCandidate> Candidates;
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		UHP_NestComponent* Nest = Weak.Get();
		if (!IsValid(Nest) || Nest->GetStrength() < Nest->AttackThreshold)
		{
			continue;
		}

		const float Score = Nest->GetBestTargetScore();
		if (Score <= 0.f)
		{
			continue; // rien a attaquer a portee de CE nid : inutile de lui faire perdre un tour
		}

		Candidates.Add(FCandidate{ Nest, Score });
	}

	if (Candidates.Num() == 0)
	{
		return;
	}

	Candidates.Sort([](const FCandidate& A, const FCandidate& B)
	{
		// A opportunite egale, le plus charge : il enverra le plus gros groupe.
		return (A.Score != B.Score) ? (A.Score > B.Score) : (A.Nest->GetStrength() > B.Nest->GetStrength());
	});

	// UN seul par tour. Les autres gardent leur force et repasseront : ils ne perdent rien a
	// attendre, et c'est ce qui etale les attaques dans le temps.
	for (const FCandidate& Candidate : Candidates)
	{
		const int32 Sent = Candidate.Nest->TryLaunchAssault(/*bForce=*/false);
		if (Sent > 0)
		{
			NotifyAssaultLaunched(Candidate.Nest, Sent);
			return;
		}
		// Sent == 0 malgre un score positif : plafond de creatures. On essaie le suivant.
	}
}
