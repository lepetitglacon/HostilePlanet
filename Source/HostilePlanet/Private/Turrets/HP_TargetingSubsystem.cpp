#include "Turrets/HP_TargetingSubsystem.h"

#include "Core/HP_ModConfiguration.h"
#include "Threat/HP_ThreatGrid.h"
#include "Turrets/HP_TurretComponent.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPTargeting, Log, All);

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

	UE_LOG(LogHPTargeting, Log, TEXT("[HP][targeting] pret. %d tourelle(s) deja inscrite(s)."), Turrets.Num());
}

void AHP_TargetingSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(SweepTimerHandle);
	}

	Turrets.Reset();
	CellDefenders.Reset();
	TurretCell.Reset();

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

	const AActor* Owner = Turret->GetOwner();
	if (!IsValid(Owner))
	{
		return;
	}

	const TWeakObjectPtr<UHP_TurretComponent> Key(Turret);
	const FIntPoint NewCell = FHP_ThreatGrid::LocationToCell(Owner->GetActorLocation());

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
}

bool AHP_TargetingSubsystem::SetSetting(const FString& Key, float Value)
{
	if (Key.Equals(TEXT("tickhz"), ESearchCase::IgnoreCase))
	{
		Settings.TargetingTickHz = FMath::Clamp(Value, 0.5f, 60.f);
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

	Lines.Add(FString::Printf(TEXT("Ciblage (#54, lot 1) : %d tourelle(s), %d cellule(s) occupee(s)."),
		Turrets.Num(), CellDefenders.Num()));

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
