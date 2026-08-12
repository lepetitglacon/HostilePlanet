#include "Turrets/HP_TargetingSubsystem.h"

#include "Core/HP_ModConfiguration.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Threat/HP_ThreatGrid.h"
#include "Turrets/HP_TurretComponent.h"

#include "Creature/FGCreature.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "EngineUtils.h" // TActorIterator
#include "FGHealthComponent.h"
#include "GameFramework/Actor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPTargeting, Log, All);

AHP_TargetingSubsystem::FBenchCounters AHP_TargetingSubsystem::BenchCounters;

namespace
{
	/** Chronomètre de portée : cumule dans un compteur de banc et compte les appels. */
	struct FScopedTargetingTimer
	{
		FScopedTargetingTimer(double& InAccumulator, uint64& InCalls)
			: Accumulator(InAccumulator), Calls(InCalls), Start(FPlatformTime::Seconds())
		{
		}

		~FScopedTargetingTimer()
		{
			Accumulator += FPlatformTime::Seconds() - Start;
			++Calls;
		}

		double& Accumulator;
		uint64& Calls;
		double Start;
	};
}

AHP_TargetingSubsystem::AHP_TargetingSubsystem()
{
	// Rien à ticker au lot 1 : le registre bouge aux inscriptions et au balayage lent. Le tick
	// arrivera avec l'index (#107), et il sera cadencé par TargetingTickHz, pas par la frame.
	PrimaryActorTick.bCanEverTick = false;
}

AHP_TargetingSubsystem* AHP_TargetingSubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_TargetingSubsystem>();
		}
	}
	return nullptr;
}

void AHP_TargetingSubsystem::BeginPlay()
{
	Super::BeginPlay();

	ApplyConfig();

	// Les tourelles déjà présentes se sont peut-être inscrites avant nous (ordre de BeginPlay non
	// garanti entre un subsystem et les composants du monde) : le premier balayage les recale.
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			SweepTimerHandle, this, &AHP_TargetingSubsystem::Sweep, SweepIntervalS, /*bLoop=*/true);
	}

	RestartIndexTimer();

	UE_LOG(LogHPTargeting, Log, TEXT("[HP][targeting] pret. %d tourelle(s) deja inscrite(s)."), Turrets.Num());
}

void AHP_TargetingSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SweepTimerHandle);
		World->GetTimerManager().ClearTimer(IndexTimerHandle);
	}

	Turrets.Reset();
	CellDefenders.Reset();
	TurretCell.Reset();
	Candidates.Reset();
	CandidateCells.Reset();

	Super::EndPlay(EndPlayReason);
}

void AHP_TargetingSubsystem::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a déjà logué la raison. On garde les défauts du C++.
		return;
	}

	Settings.TargetingTickHz = Config.Performance.TargetingTickHz;
	Settings.IndexCellSizeCm = Config.Performance.IndexCellSizeCm;
	Settings.MaxLosTracesPerFrame = Config.Performance.MaxLosTracesPerFrame;
	Settings.LosCacheTtlS = Config.Performance.LosCacheTtlS;
	Settings.PresentationDistanceCm = Config.Performance.PresentationDistanceCm;
	Settings.bAsyncLos = Config.Performance.bAsyncLos;

	Settings.MaxTurretsPerTarget = Config.Turrets.MaxTurretsPerTarget;
	Settings.LosLostGraceS = Config.Turrets.LosLostGraceS;
}

void AHP_TargetingSubsystem::RegisterTurret(UHP_TurretComponent* Turret)
{
	if (!IsValid(Turret))
	{
		return;
	}

	Turrets.AddUnique(Turret);
	RefreshCell(Turret);
}

void AHP_TargetingSubsystem::UnregisterTurret(UHP_TurretComponent* Turret)
{
	RemoveEntry(TWeakObjectPtr<UHP_TurretComponent>(Turret));
}

void AHP_TargetingSubsystem::RemoveEntry(const TWeakObjectPtr<UHP_TurretComponent>& Key)
{
	// L'ordre compte : on sort de la cellule TANT QU'ON SAIT laquelle c'était. Une fois la clé
	// retirée de TurretCell, retrouver la tourelle voudrait dire balayer toutes les cellules.
	if (const FIntPoint* PreviousCell = TurretCell.Find(Key))
	{
		if (TArray<TWeakObjectPtr<UHP_TurretComponent>>* Defenders = CellDefenders.Find(*PreviousCell))
		{
			Defenders->Remove(Key);
			if (Defenders->Num() == 0)
			{
				CellDefenders.Remove(*PreviousCell);
			}
		}
		TurretCell.Remove(Key);
	}

	Turrets.Remove(Key);
}

void AHP_TargetingSubsystem::RefreshCell(UHP_TurretComponent* Turret)
{
	if (!IsValid(Turret))
	{
		return;
	}

	const AActor* TurretOwner = Turret->GetOwner(); // pas « Owner » : masquerait AActor::Owner (C4458 en Shipping MSVC)
	if (!IsValid(TurretOwner))
	{
		return;
	}

	const TWeakObjectPtr<UHP_TurretComponent> Key(Turret);
	const FIntPoint NewCell = FHP_ThreatGrid::LocationToCell(TurretOwner->GetActorLocation());

	if (const FIntPoint* PreviousCell = TurretCell.Find(Key))
	{
		if (*PreviousCell == NewCell)
		{
			return; // déjà au bon endroit : le cas de loin le plus fréquent (un bâtiment ne bouge pas).
		}

		if (TArray<TWeakObjectPtr<UHP_TurretComponent>>* Defenders = CellDefenders.Find(*PreviousCell))
		{
			Defenders->Remove(Key);
			if (Defenders->Num() == 0)
			{
				CellDefenders.Remove(*PreviousCell);
			}
		}
	}

	CellDefenders.FindOrAdd(NewCell).AddUnique(Key);
	TurretCell.Add(Key, NewCell);
}

const TArray<TWeakObjectPtr<UHP_TurretComponent>>* AHP_TargetingSubsystem::FindCellDefenders(const FIntPoint& Cell) const
{
	return CellDefenders.Find(Cell);
}

TArray<FIntPoint> AHP_TargetingSubsystem::GetOccupiedCells() const
{
	TArray<FIntPoint> Cells;
	CellDefenders.GenerateKeyArray(Cells);

	Cells.Sort([](const FIntPoint& A, const FIntPoint& B)
	{
		return A.X != B.X ? A.X < B.X : A.Y < B.Y;
	});

	return Cells;
}

void AHP_TargetingSubsystem::Sweep()
{
	// Deux passes distinctes : on retire d'abord les mortes (sinon RefreshCell travaillerait sur des
	// pointeurs pendants), on recale ensuite les vivantes.
	for (int32 i = Turrets.Num() - 1; i >= 0; --i)
	{
		// La CLÉ d'abord : une tourelle détruite ne rend plus de pointeur, mais sa clé weak sort
		// encore les entrées mortes des maps.
		const TWeakObjectPtr<UHP_TurretComponent> Key = Turrets[i];
		UHP_TurretComponent* Turret = Key.Get();

		if (!IsValid(Turret) || !IsValid(Turret->GetOwner()))
		{
			RemoveEntry(Key);
			continue;
		}

		RefreshCell(Turret);
	}

	// Hygiène des réservations (#111) : les libérations normales passent par ReleaseTarget, mais une
	// tourelle partie au GC sans EndPlay ou un acteur-cible détruit laissent des entrées mortes. On
	// les balaie ici plutôt que de le vérifier à chaque claim.
	for (auto It = Reservations.CreateIterator(); It; ++It)
	{
		// Cible-acteur morte : la clé weak ne redeviendra jamais valide, l'entrée entière est à jeter.
		// (Un weak jamais assigné est le cas numérique — lui ne s'invalide pas.)
		if (!It->Key.Actor.IsExplicitlyNull() && !It->Key.Actor.IsValid())
		{
			It.RemoveCurrent();
			continue;
		}

		It->Value.RemoveAll([](const TWeakObjectPtr<UHP_TurretComponent>& Claim)
		{
			return !Claim.IsValid();
		});

		if (It->Value.Num() == 0)
		{
			It.RemoveCurrent();
		}
	}
}

void AHP_TargetingSubsystem::RestartIndexTimer()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const float Period = 1.f / FMath::Max(0.5f, Settings.TargetingTickHz);
	World->GetTimerManager().SetTimer(
		IndexTimerHandle, this, &AHP_TargetingSubsystem::RebuildIndex, Period, /*bLoop=*/true);
}

FIntPoint AHP_TargetingSubsystem::IndexCellFor(const FVector& Location) const
{
	const float Size = FMath::Max(100.f, Settings.IndexCellSizeCm);
	return FIntPoint(
		FMath::FloorToInt(static_cast<float>(Location.X) / Size),
		FMath::FloorToInt(static_cast<float>(Location.Y) / Size));
}

void AHP_TargetingSubsystem::RebuildIndex()
{
	// Aucune tourelle = aucun index. Une partie où le joueur n'a rien posé du mod ne doit pas payer
	// une seule microseconde de ciblage.
	if (Turrets.Num() == 0)
	{
		if (Candidates.Num() > 0)
		{
			Candidates.Reset();
			CandidateCells.Reset();
		}
		return;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	FScopedTargetingTimer Timer(BenchCounters.IndexSec, BenchCounters.Rebuilds);

	// Reset() et pas Empty() : on garde la mémoire déjà allouée d'un tick sur l'autre. Une horde
	// fait grandir les tableaux une fois, pas cinq fois par seconde.
	Candidates.Reset();
	CandidateByMobId.Reset();
	for (TPair<FIntPoint, TArray<int32>>& Cell : CandidateCells)
	{
		Cell.Value.Reset();
	}

	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);

	// LE parcours du monde. Un seul, ici, pour toutes les tourelles — c'est tout le propos de #54.
	for (TActorIterator<AFGCreature> It(World); It; ++It)
	{
		AFGCreature* Creature = *It;
		if (!IsValid(Creature))
		{
			continue;
		}

		// Les cadavres restent des acteurs un moment. Le filtre était payé par CHAQUE tourelle pour
		// CHAQUE créature ; il est désormais payé une fois.
		const UFGHealthComponent* Health = Creature->GetHealthComponent();
		if (!Health || Health->IsDead())
		{
			continue;
		}

		FHP_TargetHandle& Handle = Candidates.AddDefaulted_GetRef();
		Handle.Actor = Creature;
		Handle.Location = Creature->GetActorLocation();
		// L'espèce se résout ICI et pas au scan de chaque tourelle : le cache du director rend la
		// question gratuite par classe, et les politiques (#111) en ont besoin sur chaque candidat.
		Handle.SpeciesIndex = Fauna ? Fauna->ResolveSpeciesIndex(Creature->GetClass()) : 0;
	}

	// LES CIBLES SANS ACTEUR (#110). Loin du joueur, une vague est une liste de records : sans cette
	// boucle, une tourelle éloignée regarderait passer 1200 mobs en n'en voyant que 43.
	//
	// Le director ne rend QUE la forme Numeric — les autres viennent d'être indexées ci-dessus par
	// leur acteur, et les compter deux fois ferait tirer deux fois sur le même mob.
	if (Fauna)
	{
		static TArray<FHP_MobLocation> NumericMobs; // tampon réutilisé : game thread uniquement.
		Fauna->CollectNumericMobs(NumericMobs);

		for (const FHP_MobLocation& Mob : NumericMobs)
		{
			FHP_TargetHandle& Handle = Candidates.AddDefaulted_GetRef();
			Handle.MobId = Mob.MobId;
			Handle.GroupKey = Mob.GroupKey;
			Handle.Location = Mob.Location;
			Handle.SpeciesIndex = Mob.SpeciesIndex;
		}
	}

	// Hachage : une passe séparée, après remplissage, pour que les indices soient stables (un
	// AddDefaulted peut réallouer le tableau en cours de route).
	for (int32 Index = 0; Index < Candidates.Num(); ++Index)
	{
		CandidateCells.FindOrAdd(IndexCellFor(Candidates[Index].Location)).Add(Index);
		if (Candidates[Index].MobId != 0)
		{
			CandidateByMobId.Add(Candidates[Index].MobId, Index);
		}
	}

	// Les cellules vidées ne sont pas retirées : elles se remplissent à nouveau au prochain tick,
	// et leur nombre est borné par l'étendue occupée, pas par le temps.
	LastRebuildTime = World->GetTimeSeconds();
	BenchCounters.LastCandidates = Candidates.Num();
}

void AHP_TargetingSubsystem::QueryTargets(const FVector& Center, float RadiusCm, TArray<FHP_TargetHandle>& OutTargets) const
{
	FScopedTargetingTimer Timer(BenchCounters.QuerySec, BenchCounters.Queries);

	OutTargets.Reset();

	if (Candidates.Num() == 0 || RadiusCm <= 0.f)
	{
		return;
	}

	const FIntPoint MinCell = IndexCellFor(Center - FVector(RadiusCm, RadiusCm, 0.f));
	const FIntPoint MaxCell = IndexCellFor(Center + FVector(RadiusCm, RadiusCm, 0.f));
	const float RadiusSq = RadiusCm * RadiusCm;

	for (int32 X = MinCell.X; X <= MaxCell.X; ++X)
	{
		for (int32 Y = MinCell.Y; Y <= MaxCell.Y; ++Y)
		{
			const TArray<int32>* Bucket = CandidateCells.Find(FIntPoint(X, Y));
			if (!Bucket)
			{
				continue;
			}

			for (const int32 Index : *Bucket)
			{
				const FHP_TargetHandle& Candidate = Candidates[Index];

				// La position est celle de l'indexation, vieille d'un tick au plus. À 5 Hz et 300
				// cm/s, un mob a bougé de 60 cm : sans effet sur un choix borné par 3000 cm de
				// portée, et l'appelant revalide de toute façon avant de tirer.
				if (FVector::DistSquared(Center, Candidate.Location) > RadiusSq)
				{
					continue;
				}

				OutTargets.Add(Candidate);
			}
		}
	}

	// Tri par distance : presque gratuit sur une poignée de candidats, et il évite à chaque tourelle
	// de refaire le même travail pour trouver « la plus proche ».
	OutTargets.Sort([&Center](const FHP_TargetHandle& A, const FHP_TargetHandle& B)
	{
		return FVector::DistSquared(Center, A.Location) < FVector::DistSquared(Center, B.Location);
	});
}

bool AHP_TargetingSubsystem::RefreshHandleLocation(FHP_TargetHandle& Handle) const
{
	if (Handle.MobId == 0)
	{
		return Handle.Actor.IsValid(); // un acteur porte sa propre position, rien à recaler.
	}

	const int32* Index = CandidateByMobId.Find(Handle.MobId);
	if (!Index || !Candidates.IsValidIndex(*Index))
	{
		return false; // plus dans l'index : tué, promu en acteur, ou groupe dissous. À lâcher.
	}

	Handle.Location = Candidates[*Index].Location;
	return true;
}

int32 AHP_TargetingSubsystem::GetClaimCount(const FHP_TargetHandle& Target) const
{
	const TArray<TWeakObjectPtr<UHP_TurretComponent>>* Claims = Reservations.Find(FTargetKey(Target));
	return Claims ? Claims->Num() : 0;
}

void AHP_TargetingSubsystem::ClaimTarget(const FHP_TargetHandle& Target, UHP_TurretComponent* Turret)
{
	if (!Target.IsValidTarget() || !IsValid(Turret))
	{
		return;
	}

	Reservations.FindOrAdd(FTargetKey(Target)).AddUnique(Turret);
}

void AHP_TargetingSubsystem::ReleaseTarget(const FHP_TargetHandle& Target, UHP_TurretComponent* Turret)
{
	const FTargetKey Key(Target);
	if (TArray<TWeakObjectPtr<UHP_TurretComponent>>* Claims = Reservations.Find(Key))
	{
		Claims->Remove(TWeakObjectPtr<UHP_TurretComponent>(Turret));
		if (Claims->Num() == 0)
		{
			Reservations.Remove(Key);
		}
	}
}

float AHP_TargetingSubsystem::GetIndexAgeSeconds() const
{
	const UWorld* World = GetWorld();
	if (!World || LastRebuildTime < 0.f)
	{
		return -1.f;
	}

	return World->GetTimeSeconds() - LastRebuildTime;
}

bool AHP_TargetingSubsystem::SetSetting(const FString& Key, float Value)
{
	if (Key.Equals(TEXT("tickhz"), ESearchCase::IgnoreCase))
	{
		Settings.TargetingTickHz = FMath::Clamp(Value, 0.5f, 60.f);
		RestartIndexTimer(); // sinon le nouveau réglage ne prendrait effet qu'au rechargement.
	}
	else if (Key.Equals(TEXT("cellsize"), ESearchCase::IgnoreCase))
	{
		Settings.IndexCellSizeCm = FMath::Clamp(Value, 500.f, 50000.f);
	}
	else if (Key.Equals(TEXT("maxtraces"), ESearchCase::IgnoreCase))
	{
		Settings.MaxLosTracesPerFrame = FMath::Clamp(FMath::RoundToInt(Value), 1, 4096);
	}
	else if (Key.Equals(TEXT("losttl"), ESearchCase::IgnoreCase))
	{
		Settings.LosCacheTtlS = FMath::Clamp(Value, 0.f, 10.f);
	}
	else if (Key.Equals(TEXT("losmove"), ESearchCase::IgnoreCase))
	{
		Settings.LosCacheMoveToleranceCm = FMath::Clamp(Value, 0.f, 10000.f);
	}
	else if (Key.Equals(TEXT("losgrace"), ESearchCase::IgnoreCase))
	{
		Settings.LosLostGraceS = FMath::Clamp(Value, 0.f, 30.f);
	}
	else if (Key.Equals(TEXT("presentation"), ESearchCase::IgnoreCase))
	{
		Settings.PresentationDistanceCm = FMath::Clamp(Value, 0.f, 200000.f);
	}
	else if (Key.Equals(TEXT("maxperTarget"), ESearchCase::IgnoreCase))
	{
		Settings.MaxTurretsPerTarget = FMath::Clamp(FMath::RoundToInt(Value), 1, 64);
	}
	else if (Key.Equals(TEXT("asynclos"), ESearchCase::IgnoreCase))
	{
		Settings.bAsyncLos = !FMath::IsNearlyZero(Value);
	}
	else
	{
		return false;
	}

	return true;
}

TArray<FString> AHP_TargetingSubsystem::GetSettingsReport() const
{
	TArray<FString> Lines;
	Lines.Add(FString::Printf(TEXT("tickhz=%.1f  cellsize=%.0f  maxtraces=%d  asynclos=%s"),
		Settings.TargetingTickHz, Settings.IndexCellSizeCm, Settings.MaxLosTracesPerFrame,
		Settings.bAsyncLos ? TEXT("on") : TEXT("off")));
	Lines.Add(FString::Printf(TEXT("losttl=%.2f  losmove=%.0f  losgrace=%.2f"),
		Settings.LosCacheTtlS, Settings.LosCacheMoveToleranceCm, Settings.LosLostGraceS));
	Lines.Add(FString::Printf(TEXT("presentation=%.0f  maxpertarget=%d"),
		Settings.PresentationDistanceCm, Settings.MaxTurretsPerTarget));
	return Lines;
}

TArray<FString> AHP_TargetingSubsystem::GetReport() const
{
	TArray<FString> Lines;

	Lines.Add(FString::Printf(TEXT("Ciblage (#54) : %d tourelle(s), %d cellule(s) defendue(s)."),
		Turrets.Num(), CellDefenders.Num()));

	// L'âge de l'index est le premier chiffre à regarder quand les tourelles ne tirent plus : s'il
	// dépasse un tick de ciblage, c'est la reconstruction qui ne tourne plus, pas la visée.
	const float Age = GetIndexAgeSeconds();
	// Le partage acteurs / records est LE chiffre qui dit si #110 fait son travail : avant lui, une
	// vague de 1200 mobs n'offrait que 43 cibles.
	int32 NumericCount = 0;
	for (const FHP_TargetHandle& Candidate : Candidates)
	{
		if (!Candidate.Actor.IsValid())
		{
			++NumericCount;
		}
	}

	Lines.Add(FString::Printf(TEXT("  index : %d cible(s) dont %d sans acteur, %d case(s), age %s"),
		Candidates.Num(), NumericCount, CandidateCells.Num(),
		Age < 0.f ? TEXT("jamais construit") : *FString::Printf(TEXT("%.2f s"), Age)));

	// Les réservations disent si l'anti-doublon travaille : « 8 tourelles, 4 cibles réservées »
	// = le feu se répartit ; « 8 tourelles, 1 cible » = tout le monde s'acharne encore.
	int32 TotalClaims = 0;
	for (const auto& Reservation : Reservations)
	{
		TotalClaims += Reservation.Value.Num();
	}
	Lines.Add(FString::Printf(TEXT("  reservations : %d cible(s) engagee(s), %d claim(s), max %d/cible"),
		Reservations.Num(), TotalClaims, Settings.MaxTurretsPerTarget));

	// La comptabilité des morts (#112) : les kills numériques vus par le director face à la somme
	// revendiquée par les tourelles. Si le premier monte plus vite que la part numérique du second,
	// des records meurent par un chemin que personne ne compte.
	if (const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
	{
		int32 TurretKills = 0;
		for (const TWeakObjectPtr<UHP_TurretComponent>& TurretPtr : Turrets)
		{
			if (const UHP_TurretComponent* Turret = TurretPtr.Get())
			{
				TurretKills += Turret->Kills;
			}
		}
		Lines.Add(FString::Printf(TEXT("  kills : %d numeriques (director) / %d revendiques (tourelles, acteurs inclus)"),
			Fauna->GetNumericKillCount(), TurretKills));
	}

	// Les cellules d'abord, l'inventaire ensuite : au banc on veut voir la répartition d'un coup
	// d'œil, pas dérouler 25 lignes avant d'y arriver.
	const TArray<FIntPoint> Cells = GetOccupiedCells();
	for (const FIntPoint& Cell : Cells)
	{
		const TArray<TWeakObjectPtr<UHP_TurretComponent>>* Defenders = CellDefenders.Find(Cell);
		const int32 Count = Defenders ? Defenders->Num() : 0;
		const FVector Center = FHP_ThreatGrid::CellCenter(Cell);

		Lines.Add(FString::Printf(TEXT("  cellule (%d,%d) centre %.0f/%.0f : %d tourelle(s)"),
			Cell.X, Cell.Y, Center.X, Center.Y, Count));
	}

	Lines.Append(GetSettingsReport());

	return Lines;
}
