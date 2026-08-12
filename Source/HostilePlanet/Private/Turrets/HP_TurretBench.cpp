#include "Turrets/HP_TurretBench.h"

#include "Turrets/HP_TargetingSubsystem.h"
#include "Turrets/HP_TurretComponent.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Debug/HP_DebugHud.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Misc/DateTime.h"
#include "HAL/FileManager.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPTurretBench, Log, All);

TWeakObjectPtr<AHP_TurretBench> AHP_TurretBench::ActiveBench;

// ---------------------------------------------------------------------------
// Le socle
// ---------------------------------------------------------------------------

AHP_TurretStand::AHP_TurretStand()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	MeshComponent->SetMobility(EComponentMobility::Movable); // spawné au runtime : Static log-spammerait
	RootComponent = MeshComponent;

	// Le rotor : petit, reconnaissable, déjà utilisé comme placeholder par le kit de maintenance.
	// ⚠️ ConstructorHelpers UNIQUEMENT ici, chemin VÉRIFIÉ sur le disque.
	static ConstructorHelpers::FObjectFinder<UStaticMesh> StandMesh(
		TEXT("/Game/FactoryGame/Resource/Parts/Rotor/SM_Rotor_01.SM_Rotor_01"));
	if (StandMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(StandMesh.Object);
	}

	// Grossi ×3 pour se voir de loin, et BLOQUANT : un socle est un obstacle — deux tourelles
	// peuvent se masquer la ligne de vue, exactement comme deux bâtiments réels le feraient.
	MeshComponent->SetWorldScale3D(FVector(3.f));
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
	MeshComponent->SetCollisionResponseToAllChannels(ECR_Block);
}

// ---------------------------------------------------------------------------
// Le banc
// ---------------------------------------------------------------------------

AHP_TurretBench::AHP_TurretBench()
{
	// Le tick par frame ne fait que compter les frames et rafraîchir la fenêtre HUD : la logique de
	// vague tourne sur un timer lent (BenchTick, 2 Hz). Compter les frames exige d'être appelé à
	// chaque frame — c'est le prix d'une mesure de fps sans `stat unit` (absent en Shipping).
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = true;
}

AHP_TurretBench* AHP_TurretBench::Get()
{
	return ActiveBench.Get();
}

AHP_TurretBench* AHP_TurretBench::StartBench(UWorld* World, const FVector& InCenter,
	int32 InTurretCount, int32 InWaveSize, float InInterWaveDelayS, bool bInRamp,
	bool bInAssault, float InAssaultDistM)
{
	if (!World)
	{
		return nullptr;
	}

	// Le banc dépend de la machinerie du director (spawn de bench + boids) : sans lui, rien à mesurer.
	if (!AHP_FaunaDirector::Get(World))
	{
		return nullptr;
	}

	// Un seul banc à la fois : relancer la commande remplace la session en cours.
	if (AHP_TurretBench* Existing = ActiveBench.Get())
	{
		Existing->StopBench(TEXT("remplace par un nouveau /turret bench"));
	}

	AHP_TurretBench* Bench = World->SpawnActor<AHP_TurretBench>(
		AHP_TurretBench::StaticClass(), InCenter, FRotator::ZeroRotator);
	if (!Bench)
	{
		return nullptr;
	}

	Bench->Center = InCenter;
	Bench->TurretCount = FMath::Clamp(InTurretCount, 1, 200);
	Bench->WaveSize = FMath::Clamp(InWaveSize, 1, 5000);
	Bench->InterWaveDelay = FMath::Max(InInterWaveDelayS, 0.5f);
	Bench->bRampMode = bInRamp;
	Bench->bAssaultMode = bInAssault;
	Bench->AssaultDistanceCm = FMath::Clamp(InAssaultDistM, 80.f, 2000.f) * 100.f;

	ActiveBench = Bench;

	const int32 Placed = Bench->SpawnTurretRing();
	if (Placed == 0)
	{
		Bench->StopBench(TEXT("aucun socle posable (sol introuvable autour du centre)"));
		return nullptr;
	}

	// Compteurs remis à zéro au départ du banc : les totaux d'avant (partie normale) ne doivent pas
	// polluer la première vague. Photo initiale prise dans SpawnWave.
	UHP_TurretComponent::ResetBenchCounters();
	AHP_TargetingSubsystem::ResetBenchCounters();

	// Plancher ambiant : les hostiles déjà chargés dans la zone. La fin de vague se jugera contre
	// LUI — attendre zéro avec de la faune ambiante autour rendait la vague infinissable.
	if (AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(World))
	{
		Bench->AmbientBaseline = Fauna->CountHostileCreatures();
	}
	if (Bench->AmbientBaseline > 0)
	{
		UE_LOG(LogHPTurretBench, Warning,
			TEXT("[HP][bench] %d hostile(s) ambiants deja charges : la fin de vague se juge contre ce plancher. Pour une mesure propre : /fauna vanilla off puis /fauna kill avant le banc."),
			Bench->AmbientBaseline);
	}

	// Les compteurs du director repartent aussi de zéro, et le CSV s'ouvre.
	AHP_FaunaDirector::ResetPerfCounters();
	Bench->OpenCsv();

	// Première vague tout de suite (au prochain BenchTick).
	Bench->NextWaveAt = World->GetTimeSeconds();

	UE_LOG(LogHPTurretBench, Log,
		TEXT("[HP][bench] DEPART mode=%s | T=%d (demande %d) vague=%d intervalle=%.1fs ramp=%d | centre=%s anneau=%.0fm spawn=%.0fm budget=%.1fms"),
		bInAssault ? TEXT("assault") : TEXT("poches"),
		Placed, InTurretCount, Bench->WaveSize, Bench->InterWaveDelay, bInRamp ? 1 : 0,
		*InCenter.ToCompactString(), Bench->RingRadius / 100.f,
		(bInAssault ? Bench->AssaultDistanceCm : Bench->SpawnDistance) / 100.f, Bench->BudgetMs);

	return Bench;
}

void AHP_TurretBench::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			BenchTimerHandle, this, &AHP_TurretBench::BenchTick, 0.5f, /*bLoop=*/true);
	}

	WindowStart = TakeSnapshot();

	// La section HUD vit avec le banc : rien à l'écran quand il n'y a rien à mesurer. Le fournisseur
	// doit être BON MARCHÉ (règle du HUD) : il ne lit que des lignes déjà composées par BenchTick.
	FHP_DebugHud::RegisterSection(TEXT("turrets"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			GetStatusLines(Out);
		}));
}

void AHP_TurretBench::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FHP_DebugHud::UnregisterSection(TEXT("turrets"));

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BenchTimerHandle);
	}

	if (ActiveBench.Get() == this)
	{
		ActiveBench = nullptr;
	}

	Super::EndPlay(EndPlayReason);
}

void AHP_TurretBench::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	++FrameCount;

	// Fenêtre HUD (~1 s) : on recompose la ligne de coûts à intervalle, pas à chaque frame.
	const FSnapshot Now = TakeSnapshot();
	if (Now.WorldTime - WindowStart.WorldTime >= 1.0)
	{
		WindowLine = FormatDelta(WindowStart, Now);
		WindowStart = Now;
	}

	// Une ligne de CSV par seconde, pendant TOUTE la session (vagues et entre-deux).
	if (!CsvPath.IsEmpty() && Now.WorldTime >= NextCsvAt)
	{
		WriteCsvRow();
		NextCsvAt = Now.WorldTime + 1.0;
	}
}

void AHP_TurretBench::OpenCsv()
{
	// Saved/HostilePlanet/ du JEU : sous Proton, ça atterrit dans le préfixe — le même dossier que
	// FactoryGame.log, donc trouvable d'un coup d'œil et lisible depuis l'hôte Linux.
	const FString Dir = FPaths::Combine(FPaths::ProjectSavedDir(), TEXT("HostilePlanet"));
	IFileManager::Get().MakeDirectory(*Dir, /*Tree=*/true);

	CsvPath = FPaths::Combine(Dir, FString::Printf(TEXT("bench_%s.csv"),
		*FDateTime::Now().ToString(TEXT("%Y%m%d-%H%M%S"))));

	// Séparateur ';' : c'est lui qu'Excel/LibreOffice en locale française ouvrent sans assistant.
	//
	// `cadavres` et `densite` sont les deux colonnes qui manquaient au premier CSV : elles
	// séparent les deux facteurs que la première analyse ne pouvait que déduire ensemble — les
	// morts qui restent des acteurs, et la foule qui se tasse (#83).
	// `tourelles` : sans elle, la moitié du critère de sortie de #107 — « le coût ne croît plus avec
	// le nombre de tourelles » — n'est pas verifiable a posteriori. Deux runs de configurations
	// differentes se ressemblent trop dans le CSV pour qu'on s'en souvienne.
	const FString Header = TEXT("t_s;vague;mode;tourelles;vivants;num;vis;inst;van;cadavres;")
		TEXT("movers;rayon_m;densite_100m2;nocollide;directmove;tirs;kills;")
		TEXT("scan_ms;los_ms;fire_ms;index_ms;score_ms;cibles;dirtick_ms;spawnq_ms;corpses_ms;")
		TEXT("window_ms;sync_ms;growth_ms;pendings;steer_ms;boids_ms;agents;")
		TEXT("frames;frame_ms;fps;residu_ms\n");
	FFileHelper::SaveStringToFile(Header, *CsvPath);

	CsvStartTime = FPlatformTime::Seconds();
	CsvLast = TakeSnapshot();
	CsvLastDirTickSec = 0.0;
	CsvLastSteerSec = 0.0;
	CsvLastBoidsSec = 0.0;
	CsvLastSpawnQueueSec = 0.0;
	CsvLastCorpseSec = 0.0;
	CsvLastWindowSec = 0.0;
	CsvLastSyncSec = 0.0;
	CsvLastGrowthSec = 0.0;
	CsvLastBoidsAgents = 0;
	CsvLastKills = 0;
	NextCsvAt = CsvStartTime + 1.0;

	UE_LOG(LogHPTurretBench, Log, TEXT("[HP][bench] CSV : %s"), *CsvPath);
}

void AHP_TurretBench::WriteCsvRow()
{
	const FSnapshot Now = TakeSnapshot();
	const double Seconds = Now.WorldTime - CsvLast.WorldTime;
	const uint64 Frames = Now.Frames - CsvLast.Frames;
	if (Seconds <= 0.0 || Frames == 0)
	{
		return;
	}

	// Formes : la répartition RÉELLE du director à cet instant (dérivée des records, #72).
	// Plus les deux mesures de #83 : les cadavres (acteurs morts encore là) et la densité du
	// troupeau vivant — c'est elle, pas l'effectif, qu'on soupçonne de piloter la frame.
	int32 Numeric = 0, Visual = 0, Instantiated = 0, Vanilla = 0;
	int32 Corpses = 0, Movers = 0;
	float RadiusCm = 0.f, Density = 0.f;
	bool bNoCollide = false, bDirectMove = false;
	if (const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
	{
		Fauna->GetFormCounts(Numeric, Visual, Instantiated, Vanilla);
		Corpses = Fauna->CountCorpses();
		Fauna->GetCrowdStats(Movers, RadiusCm, Density);
		bNoCollide = Fauna->IsNoInterMobCollision();
		bDirectMove = Fauna->IsDirectVisualMovement();
	}

	// Kills : la somme des tourelles — départage « tués par la défense » de « disparus autrement »
	// (l'anomalie des ~390 disparus pour ~99 kills possibles de la première session).
	int32 Kills = 0;
	for (const UHP_TurretComponent* Turret : UHP_TurretComponent::GetAllTurrets())
	{
		Kills += Turret->Kills;
	}

	const AHP_FaunaDirector::FPerfCounters& Perf = AHP_FaunaDirector::GetPerfCounters();

	// Tout en DELTAS sur la fenêtre écoulée (~1 s), en millisecondes totales de la fenêtre.
	const double ScanMs = (Now.ScanSec - CsvLast.ScanSec) * 1000.0;
	const double LosMs = (Now.LosSec - CsvLast.LosSec) * 1000.0;
	const double FireMs = (Now.FireSec - CsvLast.FireSec) * 1000.0;

	// #107 : `index_ms` est payé UNE FOIS pour toutes les tourelles, `score_ms` est la part de
	// `scan_ms` passée à interroger l'index. `scan_ms - los_ms - score_ms` est ce qui reste
	// d'itération pure côté tourelle — c'est ce chiffre-là qui doit être devenu négligeable.
	const double IndexMs = (Now.IndexSec - CsvLast.IndexSec) * 1000.0;
	const double ScoreMs = (Now.QuerySec - CsvLast.QuerySec) * 1000.0;

	// Ventilation du director. `spawnq` et `corpses` sont DES PARTS de `dirtick` ; `window`,
	// `sync` et `growth` tournent sur timers, donc s'AJOUTENT à dirtick — le coût director complet
	// est dirtick + window + sync + growth.
	const double SpawnQueueMs = (Perf.SpawnQueueSec - CsvLastSpawnQueueSec) * 1000.0;
	const double CorpsesMs = (Perf.CorpseSec - CsvLastCorpseSec) * 1000.0;
	const double WindowMs = (Perf.WindowSec - CsvLastWindowSec) * 1000.0;
	const double SyncMs = (Perf.SyncSec - CsvLastSyncSec) * 1000.0;
	const double GrowthMs = (Perf.GrowthSec - CsvLastGrowthSec) * 1000.0;

	int32 Pendings = 0;
	if (const AHP_FaunaDirector* FaunaForQueue = AHP_FaunaDirector::Get(this))
	{
		Pendings = FaunaForQueue->GetPendingSpawnCount();
	}
	const double DirTickMs = (Perf.TickSec - CsvLastDirTickSec) * 1000.0;
	const double SteerMs = (Perf.SteerSec - CsvLastSteerSec) * 1000.0;
	const double BoidsMs = (Perf.BoidsSec - CsvLastBoidsSec) * 1000.0;
	const double FrameMs = Seconds * 1000.0 / static_cast<double>(Frames);

	// Le résidu : ce que la seconde a coûté MOINS ce qu'on a mesuré nous-mêmes. C'est le moteur —
	// mouvement, collision, rendu des acteurs. S'il domine, le coupable n'est ni les boids ni les
	// tourelles : c'est l'application du mouvement (#83).
	// `index_ms` entre dans le résidu : c'est du temps que le mod dépense, au même titre que le
	// scan. Les postes sur timers (window/sync/growth) aussi — ils n'étaient PAS dans dirtick.
	const double ResiduMs = (Seconds * 1000.0) - ScanMs - LosMs - FireMs - IndexMs - DirTickMs
		- WindowMs - SyncMs - GrowthMs;

	const FString Row = FString::Printf(
		TEXT("%.1f;%d;%s;%d;%d;%d;%d;%d;%d;%d;%d;%.1f;%.2f;%d;%d;%llu;%d;")
		TEXT("%.3f;%.3f;%.3f;%.3f;%.3f;%d;%.3f;%.3f;%.3f;%.3f;%.3f;%.3f;%d;%.3f;%.3f;%llu;%llu;%.2f;%.1f;%.1f\n"),
		Now.WorldTime - CsvStartTime,
		CurrentWave,
		bAssaultMode ? TEXT("assault") : TEXT("poches"),
		Stands.Num(),
		AliveCache, Numeric, Visual, Instantiated, Vanilla,
		Corpses, Movers, RadiusCm / 100.f, Density, bNoCollide ? 1 : 0, bDirectMove ? 1 : 0,
		Now.Shots, Kills,
		ScanMs, LosMs, FireMs, IndexMs, ScoreMs, Now.Candidates,
		DirTickMs, SpawnQueueMs, CorpsesMs, WindowMs, SyncMs, GrowthMs, Pendings, SteerMs, BoidsMs,
		Perf.BoidsAgents - CsvLastBoidsAgents,
		Frames, FrameMs,
		static_cast<double>(Frames) / Seconds,
		ResiduMs);

	FFileHelper::SaveStringToFile(Row, *CsvPath,
		FFileHelper::EEncodingOptions::AutoDetect, &IFileManager::Get(), FILEWRITE_Append);

	CsvLast = Now;
	CsvLastDirTickSec = Perf.TickSec;
	CsvLastSteerSec = Perf.SteerSec;
	CsvLastBoidsSec = Perf.BoidsSec;
	CsvLastSpawnQueueSec = Perf.SpawnQueueSec;
	CsvLastCorpseSec = Perf.CorpseSec;
	CsvLastWindowSec = Perf.WindowSec;
	CsvLastSyncSec = Perf.SyncSec;
	CsvLastGrowthSec = Perf.GrowthSec;
	CsvLastBoidsAgents = Perf.BoidsAgents;
	CsvLastKills = Kills;
}

int32 AHP_TurretBench::SpawnTurretRing()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	int32 Placed = 0;
	for (int32 i = 0; i < TurretCount; ++i)
	{
		const float Angle = 2.f * PI * static_cast<float>(i) / static_cast<float>(TurretCount);
		const FVector OnRing = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * RingRadius;

		// Chaque socle cherche SON sol : l'anneau peut chevaucher une pente, un surplomb, une falaise.
		FCollisionQueryParams QueryParams;
		FHitResult Hit;
		const bool bGround = World->LineTraceSingleByChannel(Hit,
			OnRing + FVector(0.f, 0.f, 3000.f), OnRing - FVector(0.f, 0.f, 100000.f),
			ECC_Visibility, QueryParams);
		if (!bGround)
		{
			continue; // pas de sol (cellule non chargée ?) : socle sauté, compté dans le log de départ
		}

		AHP_TurretStand* Stand = World->SpawnActor<AHP_TurretStand>(
			AHP_TurretStand::StaticClass(), Hit.ImpactPoint, FRotator::ZeroRotator);
		if (!Stand)
		{
			continue;
		}

		// Armé en mode INTERNE : timer de tir propre, munitions infinies — le chemin de scan est
		// identique à la vraie tourelle, et c'est LUI qu'on mesure.
		UHP_TurretComponent::FindOrAdd(Stand);
		Stands.Add(Stand);
		++Placed;
	}

	return Placed;
}

void AHP_TurretBench::SpawnWave()
{
	UWorld* World = GetWorld();
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!World || !Fauna)
	{
		StopBench(TEXT("director de faune disparu"));
		return;
	}

	++CurrentWave;

	int32 Spawned = 0;
	if (bAssaultMode)
	{
		// LE DIRECTOR JOUE, LE BANC REGARDE : un vrai assaut (LaunchAssault, comme /wave et les
		// nids), parti à AssaultDistanceCm dans une direction qui tourne à chaque vague. C'est le
		// director qui décide des formes selon la distance — numérique en route, Visual dans la
		// fenêtre, complète au contact — avec SES budgets et SON hystérésis : la vague mesurée est
		// exactement celle que le jeu livrera.
		const float Angle = 2.f * PI * static_cast<float>(CurrentWave % 8) / 8.f;
		const FVector Origin = Center + FVector(FMath::Cos(Angle), FMath::Sin(Angle), 0.f) * AssaultDistanceCm;
		Spawned = Fauna->LaunchAssault(NAME_None, Origin, Center, WaveSize);

		if (Spawned == 0)
		{
			StopBench(FString::Printf(
				TEXT("vague %d : assaut refuse (plafond de %d assauts atteint ?)"),
				CurrentWave, Fauna->MaxActiveAssaults));
			return;
		}
	}
	else
	{
		// Quatre poches aux points cardinaux : la vague ARRIVE de l'extérieur et converge. `noai` :
		// pas de controller, pilotage en boids — un COÛT CONTRÔLÉ (on sait ce que chaque mob paie),
		// contrairement au mode assaut où le director module les formes.
		const int32 PerPocket = FMath::Max(1, WaveSize / 4);
		for (int32 Pocket = 0; Pocket < 4 && Spawned < WaveSize; ++Pocket)
		{
			const FVector Dir(Pocket == 0 ? 1.f : Pocket == 1 ? -1.f : 0.f,
				Pocket == 2 ? 1.f : Pocket == 3 ? -1.f : 0.f, 0.f);
			const int32 Want = FMath::Min(PerPocket, WaveSize - Spawned);
			Spawned += Fauna->SpawnBenchmarkCreatures(
				Center + Dir * SpawnDistance, Want, 1500.f, EHP_BenchStrip::NoAI);
		}

		if (Spawned == 0)
		{
			// Un banc qui ment est pire qu'un banc qui s'arrête (#70 : « un effectif amputé en
			// silence est un benchmark qui MENT »). Sol non chargé = poches trop loin d'ici.
			StopBench(FString::Printf(
				TEXT("vague %d : 0 creature nee (sans-sol=%d refus=%d) — poches trop loin ?"),
				CurrentWave, Fauna->GetLastBenchNoGround(), Fauna->GetLastBenchRefused()));
			return;
		}

		// (Re)pointe les boids vers le centre : SetSteerTest embarque les créatures de banc
		// existantes, on le relance après CHAQUE naissance pour couvrir la nouvelle vague.
		Fauna->SetSteerTest(Center);
	}

	WaveStart = TakeSnapshot();
	WaveDeadline = World->GetTimeSeconds() + WaveTimeoutS;
	NextWaveAt = 0.f;

	// La mesure périodique repart avec la vague.
	PeriodicStart = WaveStart;
	NextPeriodicLogAt = World->GetTimeSeconds() + 10.f;
	AliveCache = AmbientBaseline + Spawned;

	if (Spawned < WaveSize)
	{
		UE_LOG(LogHPTurretBench, Warning,
			TEXT("[HP][bench] vague=%d INCOMPLETE : %d/%d nees (sans-sol=%d refus=%d) — les chiffres de cette vague valent pour M=%d"),
			CurrentWave, Spawned, WaveSize, Fauna->GetLastBenchNoGround(), Fauna->GetLastBenchRefused(), Spawned);
	}
}

void AHP_TurretBench::BenchTick()
{
	UWorld* World = GetWorld();
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!World || !Fauna)
	{
		return;
	}

	const float Now = World->GetTimeSeconds();

	// Entre deux vagues : attendre l'échéance puis relancer.
	if (NextWaveAt > 0.f)
	{
		if (Now >= NextWaveAt)
		{
			SpawnWave();
		}
		return;
	}

	// Vague en cours : finie quand on retombe au plancher ambiant, ou coupée au timeout.
	if (CurrentWave > 0)
	{
		const int32 Alive = Fauna->CountHostileCreatures();
		AliveCache = Alive;

		// Ligne PÉRIODIQUE : les chiffres sortent PENDANT le combat, toutes les 10 s. Une session
		// arrêtée à la main a quand même parlé — le manque exact de la première nuit de mesures.
		if (Now >= NextPeriodicLogAt)
		{
			const FSnapshot Snap = TakeSnapshot();

			// En mode assaut, LES FORMES sont la donnée qui explique la frame : combien de mobs le
			// director a-t-il matérialisés, et en quoi. C'est ce qui a permis de prendre le poids
			// VisualCostMs en flagrant délit (session du 2026-08-09 : ~475 Visual « à 0,0035 ms »
			// pour une frame réelle de 100 ms). Parcours des records : acceptable à 0,1 Hz.
			FString Forms;
			if (bAssaultMode)
			{
				int32 Numeric = 0, Visual = 0, Instantiated = 0, Vanilla = 0;
				Fauna->GetFormCounts(Numeric, Visual, Instantiated, Vanilla);
				Forms = FString::Printf(TEXT(" | formes num=%d vis=%d inst=%d van=%d"),
					Numeric, Visual, Instantiated, Vanilla);
			}

			UE_LOG(LogHPTurretBench, Log, TEXT("[HP][bench] mesure | vague=%d T=%d vivants=%d%s | %s"),
				CurrentWave, Stands.Num(), Alive, *Forms, *FormatDelta(PeriodicStart, Snap));
			PeriodicStart = Snap;
			NextPeriodicLogAt = Now + 10.f;
		}

		// En mode assaut, retomber au plancher ne suffit pas : les mobs encore NUMÉRIQUES n'ont pas
		// d'acteur — le groupe doit aussi avoir disparu (tous morts ou dissous), sinon on couperait
		// une vague dont la moitié voyage encore.
		const bool bWaveCleared = Alive <= AmbientBaseline
			&& (!bAssaultMode || Fauna->GetAssaultGroupCount() == 0);

		if (bWaveCleared)
		{
			FinishWave(/*bTimedOut=*/false);
		}
		else if (Now > WaveDeadline)
		{
			if (bAssaultMode)
			{
				Fauna->DisbandAssaults();
			}
			Fauna->KillHostileCreatures(Center, SpawnDistance + 20000.f);
			FinishWave(/*bTimedOut=*/true);
		}
	}
}

void AHP_TurretBench::FinishWave(bool bTimedOut)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	const FSnapshot End = TakeSnapshot();
	const double WaveSeconds = End.WorldTime - WaveStart.WorldTime;
	const uint64 Frames = End.Frames - WaveStart.Frames;
	const double AvgFrameMs = Frames > 0 ? (WaveSeconds / static_cast<double>(Frames)) * 1000.0 : 0.0;

	// LA ligne de #81 : une par vague, tout dessus, dépouillable au grep.
	UE_LOG(LogHPTurretBench, Log, TEXT("[HP][bench] vague=%d%s | T=%d M=%d | duree=%.1fs tirs=%llu | %s"),
		CurrentWave, bTimedOut ? TEXT(" TIMEOUT") : TEXT(""),
		Stands.Num(), WaveSize, WaveSeconds, End.Shots - WaveStart.Shots,
		*FormatDelta(WaveStart, End));

	// Mode ramp : la rupture se juge sur la frame MOYENNE de toute la vague — un pic isolé (spawn,
	// GC) ne doit pas conclure à la place d'un plateau.
	if (bRampMode && AvgFrameMs > BudgetMs)
	{
		UE_LOG(LogHPTurretBench, Warning,
			TEXT("[HP][bench] RUPTURE a T=%d M=%d : frame moyenne %.1f ms > budget %.1f ms. C'est le chiffre de #81."),
			Stands.Num(), WaveSize, AvgFrameMs, BudgetMs);
		StopBench(TEXT("rupture atteinte (mode ramp)"));
		return;
	}

	if (bRampMode)
	{
		// Pas de RampStep configuré = la vague croît de sa taille initiale (500, 1000, 1500…).
		WaveSize += RampStep > 0 ? RampStep : FMath::Max(1, WaveSize / FMath::Max(1, CurrentWave));
	}

	NextWaveAt = World->GetTimeSeconds() + InterWaveDelay;
}

void AHP_TurretBench::StopBench(const FString& Reason)
{
	// Une vague en cours livre ses chiffres avant de mourir : ligne PARTIELLE, même format que la
	// ligne de fin, marquée comme telle.
	if (CurrentWave > 0 && NextWaveAt <= 0.f)
	{
		const FSnapshot End = TakeSnapshot();
		UE_LOG(LogHPTurretBench, Log,
			TEXT("[HP][bench] vague=%d PARTIELLE (arret) | T=%d M=%d vivants=%d | duree=%.1fs tirs=%llu | %s"),
			CurrentWave, Stands.Num(), WaveSize, AliveCache,
			End.WorldTime - WaveStart.WorldTime, End.Shots - WaveStart.Shots,
			*FormatDelta(WaveStart, End));
	}

	if (AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
	{
		Fauna->StopSteerTest();
		if (bAssaultMode)
		{
			Fauna->DisbandAssaults(); // les groupes en route disparaissent, pas seulement les acteurs
		}
		// Grand rayon : on ramasse aussi les poches à SpawnDistance. Limité quand même — un /turret
		// bench ne doit pas dépeupler la moitié de la carte.
		Fauna->KillHostileCreatures(Center, SpawnDistance + 20000.f);
	}

	for (AHP_TurretStand* Stand : Stands)
	{
		if (IsValid(Stand))
		{
			Stand->Destroy();
		}
	}
	Stands.Empty();

	UE_LOG(LogHPTurretBench, Log, TEXT("[HP][bench] FIN apres %d vague(s) — %s%s%s"),
		CurrentWave, *Reason,
		CsvPath.IsEmpty() ? TEXT("") : TEXT(" | CSV : "),
		*CsvPath);

	Destroy();
}

AHP_TurretBench::FSnapshot AHP_TurretBench::TakeSnapshot() const
{
	const UHP_TurretComponent::FBenchCounters& C = UHP_TurretComponent::GetBenchCounters();
	FSnapshot S;
	S.ScanSec = C.ScanSec;
	S.LosSec = C.LosSec;
	S.FireSec = C.FireSec;
	S.Shots = C.Shots;

	const AHP_TargetingSubsystem::FBenchCounters& T = AHP_TargetingSubsystem::GetBenchCounters();
	S.IndexSec = T.IndexSec;
	S.QuerySec = T.QuerySec;
	S.Candidates = T.LastCandidates;

	S.Frames = FrameCount;
	S.WorldTime = FPlatformTime::Seconds(); // horloge RÉELLE : la frame time se mesure en temps mur
	return S;
}

FString AHP_TurretBench::FormatDelta(const FSnapshot& From, const FSnapshot& To)
{
	const double Seconds = To.WorldTime - From.WorldTime;
	const uint64 Frames = To.Frames - From.Frames;
	if (Frames == 0 || Seconds <= 0.0)
	{
		return TEXT("(pas encore de frames)");
	}

	const double PerFrame = 1000.0 / static_cast<double>(Frames);
	return FString::Printf(
		TEXT("scan=%.3fms/f (los=%.3f) fire=%.3fms/f | frame=%.1fms (%.0f fps)"),
		(To.ScanSec - From.ScanSec) * PerFrame,
		(To.LosSec - From.LosSec) * PerFrame,
		(To.FireSec - From.FireSec) * PerFrame,
		Seconds / static_cast<double>(Frames) * 1000.0,
		static_cast<double>(Frames) / Seconds);
}

void AHP_TurretBench::GetStatusLines(TArray<FString>& OutLines) const
{
	OutLines.Add(FString::Printf(TEXT("banc[%s]: T=%d vague n°%d M=%d vivants=%d%s%s"),
		bAssaultMode ? TEXT("assault") : TEXT("poches"),
		Stands.Num(), CurrentWave, WaveSize, AliveCache,
		bRampMode ? TEXT(" [ramp]") : TEXT(""),
		NextWaveAt > 0.f ? TEXT(" (entre deux vagues)") : TEXT("")));
	OutLines.Add(WindowLine.IsEmpty() ? TEXT("mesure en cours...") : WindowLine);
}

// ---------------------------------------------------------------------------
// L'axe C : la bataille en pur calcul
// ---------------------------------------------------------------------------

FString AHP_TurretBench::RunNumericSim(int32 TurretCount, int32 MobCount,
	float MaxSimSeconds, float SimHz)
{
	TurretCount = FMath::Clamp(TurretCount, 1, 1000);
	MobCount = FMath::Clamp(MobCount, 1, 100000);
	SimHz = FMath::Clamp(SimHz, 0.5f, 30.f);

	// Les MÊMES ordres de grandeur que le combat réel : portée/dégâts/cadence des défauts du
	// composant, PV d'un hog, vitesse d'assaut de la v0.3. La sim doit coûter ce qu'elle coûtera
	// dans #57, pas moins.
	struct FSimTurret { FVector2D Pos; float Cooldown = 0.f; };
	struct FSimMob { FVector2D Pos; float Hp = 100.f; };

	const float Range = 3000.f, Damage = 10.f, FireInterval = 0.5f;
	const float MobSpeed = 300.f;      // cm/s — AssaultSpeed du director
	const float RingRadiusCm = 2000.f, SpawnDistanceCm = 6000.f;

	TArray<FSimTurret> Turrets;
	Turrets.Reserve(TurretCount);
	for (int32 i = 0; i < TurretCount; ++i)
	{
		const float Angle = 2.f * PI * static_cast<float>(i) / static_cast<float>(TurretCount);
		Turrets.Add({ FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * RingRadiusCm });
	}

	FRandomStream Rand(1337); // graine FIXE : deux runs comparables
	TArray<FSimMob> Mobs;
	Mobs.Reserve(MobCount);
	for (int32 i = 0; i < MobCount; ++i)
	{
		const float Angle = Rand.FRand() * 2.f * PI;
		const float Dist = SpawnDistanceCm + Rand.FRand() * 1500.f;
		Mobs.Add({ FVector2D(FMath::Cos(Angle), FMath::Sin(Angle)) * Dist });
	}

	// La boucle ENTIÈRE d'un coup, en temps simulé : c'est le coût brut du calcul qu'on mesure,
	// exactement ce que #57 paiera par assaut-dans-une-cellule-défendue.
	const float Dt = 1.f / SimHz;
	const double WallStart = FPlatformTime::Seconds();

	int32 Alive = MobCount, ShotsFired = 0, TicksRun = 0;
	float SimTime = 0.f;
	const float RangeSq = Range * Range;

	while (Alive > 0 && SimTime < MaxSimSeconds)
	{
		SimTime += Dt;
		++TicksRun;

		// Les mobs convergent (position = la donnée, pas de boids ici : hors champ, la formation
		// n'existe pas — seul le groupe voyage, #67).
		for (FSimMob& Mob : Mobs)
		{
			if (Mob.Hp > 0.f)
			{
				const float Len = Mob.Pos.Size();
				if (Len > 1.f)
				{
					Mob.Pos -= Mob.Pos / Len * FMath::Min(MobSpeed * Dt, Len);
				}
			}
		}

		// Chaque tourelle : cooldown, puis plus-proche-dans-la-portée — le O(T×M) qu'on chronomètre.
		for (FSimTurret& Turret : Turrets)
		{
			Turret.Cooldown -= Dt;
			while (Turret.Cooldown <= 0.f)
			{
				FSimMob* Best = nullptr;
				float BestDistSq = RangeSq;
				for (FSimMob& Mob : Mobs)
				{
					if (Mob.Hp <= 0.f)
					{
						continue;
					}
					const float DistSq = FVector2D::DistSquared(Turret.Pos, Mob.Pos);
					if (DistSq <= BestDistSq)
					{
						Best = &Mob;
						BestDistSq = DistSq;
					}
				}

				if (!Best)
				{
					Turret.Cooldown = 0.f; // rien à portée : prête, elle attend
					break;
				}

				Best->Hp -= Damage;
				++ShotsFired;
				if (Best->Hp <= 0.f)
				{
					--Alive;
				}
				Turret.Cooldown += FireInterval; // rattrape les tirs « en retard » dans ce dt
			}
		}
	}

	const double WallMs = (FPlatformTime::Seconds() - WallStart) * 1000.0;

	return FString::Printf(
		TEXT("sim %dT x %dM @ %.0fHz : %.1fs simulees en %d ticks | %.2f ms REELLES (%.4f ms/s simulee, %.1f us/tick) | tirs=%d restants=%d — observe"),
		TurretCount, MobCount, SimHz, SimTime, TicksRun, WallMs,
		SimTime > 0.f ? WallMs / SimTime : 0.0,
		TicksRun > 0 ? WallMs * 1000.0 / TicksRun : 0.0,
		ShotsFired, Alive);
}
