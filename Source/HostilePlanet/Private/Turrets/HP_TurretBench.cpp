#include "Turrets/HP_TurretBench.h"

#include "Turrets/HP_TurretComponent.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Debug/HP_DebugHud.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"
#include "TimerManager.h"
#include "UObject/ConstructorHelpers.h"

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

	UE_LOG(LogHPTurretBench, Log, TEXT("[HP][bench] FIN apres %d vague(s) — %s"), CurrentWave, *Reason);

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
