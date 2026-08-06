#include "Threat/HP_ThreatSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Subsystem/SubsystemActorManager.h"

#include "FGBuildableSubsystem.h"
#include "FGCircuitSubsystem.h"
#include "FGPowerCircuit.h"
#include "FGGameState.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableFactory.h"
#include "Components/LineBatchComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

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

void AHP_ThreatSubsystem::RebuildGrid()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
	if (!BuildableSub)
	{
		return;
	}

	// Rescan complet : on repart d'une grille vide plutôt que de tenter une réconciliation. Tant
	// que la grille est reconstruite du monde (avant #17), c'est plus simple ET plus sûr — aucune
	// cellule fantôme ne peut survivre à un démantèlement.
	Grid.Reset();

	for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
	{
		if (!IsValid(Buildable))
		{
			continue;
		}

		// L'ORIGINE de l'acteur décide de la cellule, pas ses bounds. Un convoyeur de 200 m
		// traverserait deux cellules et compterait double si on le répartissait ; un bâtiment
		// = une cellule est la règle la plus simple qui reste stable au démontage.
		const FVector Location = Buildable->GetActorLocation();
		FHP_ThreatCell& Cell = Grid.FindOrAdd(FHP_ThreatGrid::LocationToCell(Location));

		Cell.NumBuildables += 1;
		Cell.NoteZ(Location.Z);
		Cell.PowerNominalMW += GetBuildableNominalPowerMW(Buildable);
	}

	// Empreinte par cellule : mêmes coefficients que le global, pour que #20 puisse faire du
	// global la SOMME de la grille sans qu'aucun des deux ne dérive. Le temps de jeu reste
	// volontairement hors cellule : il n'appartient à aucun endroit de la carte.
	for (TPair<FIntPoint, FHP_ThreatCell>& Pair : Grid.GetCellsMutable())
	{
		FHP_ThreatCell& Cell = Pair.Value;
		Cell.Footprint = Cell.NumBuildables * WeightBuildings + Cell.PowerNominalMW * WeightPowerMW;
		Cell.bDirty = false;
	}

	// Un rescan repart de zéro : tout a potentiellement changé, le calque doit se repeindre.
	++GridRevision;
}

float AHP_ThreatSubsystem::GetBuildableNominalPowerMW(const AFGBuildable* Buildable)
{
	// Conso NOMINALE (ce que la machine tire quand elle produit), pas la conso instantanée : une
	// usine à l'arrêt faute de minerai pèse toujours sur le paysage. L'état réel est le sujet de
	// #18. Un buildable non-factory (mur, fondation, convoyeur) ne consomme rien.
	const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Buildable);
	if (!Factory || !Factory->RunsOnPower())
	{
		return 0.f;
	}
	return Factory->GetProducingPowerConsumption();
}

void AHP_ThreatSubsystem::OnBuildableAdded(AFGBuildable* Buildable)
{
	if (!IsValid(Buildable))
	{
		return;
	}

	const FVector Location = Buildable->GetActorLocation();
	FHP_ThreatCell& Cell = Grid.FindOrAdd(FHP_ThreatGrid::LocationToCell(Location));

	Cell.NumBuildables += 1;
	Cell.PowerNominalMW += GetBuildableNominalPowerMW(Buildable);
	Cell.NoteZ(Location.Z);
	Cell.bDirty = true; // l'empreinte se recalcule au prochain passage, pas ici
}

void AHP_ThreatSubsystem::OnBuildableRemoved(AFGBuildable* Buildable)
{
	if (!IsValid(Buildable))
	{
		return;
	}

	const FVector Location = Buildable->GetActorLocation();
	FHP_ThreatCell* Cell = Grid.Find(FHP_ThreatGrid::LocationToCell(Location));
	if (!Cell)
	{
		// Bâtiment retiré d'une cellule qu'on ne connaît pas : possible si le mod a été ajouté à
		// une partie en cours et que ce bâtiment est antérieur à la grille. On ignore — le
		// RebuildGrid() du BeginPlay a normalement déjà tout remis d'aplomb.
		return;
	}

	Cell->NumBuildables = FMath::Max(0, Cell->NumBuildables - 1);
	Cell->PowerNominalMW = FMath::Max(0.f, Cell->PowerNominalMW - GetBuildableNominalPowerMW(Buildable));
	Cell->bDirty = true;

	// ⚠️ MinZ/MaxZ ne RÉTRÉCIT PAS : sans la liste des bâtiments de la cellule, on ne peut pas
	// savoir quelle était la deuxième altitude la plus haute. L'étendue reste donc majorante
	// après un démantèlement, jusqu'au prochain `/threat grid rebuild`. C'est un attribut
	// indicatif (il ne pèse sur aucun calcul), pas une donnée dont dépend la menace — le coût
	// d'un index par cellule ne se justifie pas avant #18.
}

void AHP_ThreatSubsystem::RefreshDirtyCells()
{
	// On ne touche QUE les cellules salies par un ajout/retrait. C'est tout l'intérêt de #17 :
	// le coût suit le nombre de CHANGEMENTS, plus le nombre de bâtiments existants.
	int32 NumRefreshed = 0;
	for (TPair<FIntPoint, FHP_ThreatCell>& Pair : Grid.GetCellsMutable())
	{
		FHP_ThreatCell& Cell = Pair.Value;
		if (!Cell.bDirty)
		{
			continue;
		}

		Cell.Footprint = Cell.NumBuildables * WeightBuildings + Cell.PowerNominalMW * WeightPowerMW;
		Cell.bDirty = false;
		++NumRefreshed;
	}

	// Les colonnes vidées de tout bâtiment sortent de la map : le stockage reste creux même
	// après qu'un joueur a démonté une base entière.
	if (NumRefreshed > 0)
	{
		Grid.PruneEmptyCells();
		++GridRevision;
	}
}

void AHP_ThreatSubsystem::SetGridDebugDraw(bool bEnabled)
{
	bGridDebugDraw = bEnabled;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!bGridDebugDraw)
	{
		World->GetTimerManager().ClearTimer(GridDebugTimerHandle);
		ClearGridDebugLines();
		bGridDebugHasDrawn = false;
		return;
	}

	bGridDebugHasDrawn = false; // force le premier tracé
	GridDebugTick();            // tout de suite, sans attendre le timer

	// Ce timer ne DESSINE pas : il compare une cellule et sort. Le tracé, lui, n'a lieu qu'au
	// franchissement d'une frontière.
	World->GetTimerManager().SetTimer(
		GridDebugTimerHandle, this, &AHP_ThreatSubsystem::GridDebugTick,
		FMath::Max(GridDebugCheckInterval, 0.05f), /*bLoop=*/true);
}

FLinearColor AHP_ThreatSubsystem::GridDebugColorFor(const FHP_ThreatCell* Data) const
{
	// Pas de données = pas de couleur. Distinguer « je n'ai rien mesuré ici » de « j'ai mesuré
	// zéro » compte : le stockage est creux, la plupart des cellules du monde n'existent tout
	// simplement pas, et une cellule verte voudrait dire « vérifiée, calme » — ce serait faux.
	if (!Data || Data->IsEmpty())
	{
		return FLinearColor(0.25f, 0.25f, 0.25f);
	}

	const float Scale = FMath::Max(GridDebugFootprintForRed, KINDA_SMALL_NUMBER);
	const float T = FMath::Clamp(Data->Footprint / Scale, 0.f, 1.f);

	// Vert -> jaune -> rouge. Deux interpolations et pas une seule vert->rouge : une lerp directe
	// passe par un brun terne au milieu, exactement là où se trouvent la plupart des cellules.
	return (T < 0.5f)
		? FMath::Lerp(FLinearColor::Green, FLinearColor::Yellow, T * 2.f)
		: FMath::Lerp(FLinearColor::Yellow, FLinearColor::Red, (T - 0.5f) * 2.f);
}

void AHP_ThreatSubsystem::ClearGridDebugLines()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
	{
		// ClearBatch et PAS Flush : le batcher est partagé avec les tracers de tir des tourelles.
		Batcher->ClearBatch(GridDebugBatchId);
	}
}

void AHP_ThreatSubsystem::GridDebugTick()
{
	UWorld* World = GetWorld();
	if (!World || !bGridDebugDraw)
	{
		return;
	}

	const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0);
	if (!Pawn)
	{
		return;
	}

	const FVector PlayerLocation = Pawn->GetActorLocation();
	const FIntPoint PlayerCell = FHP_ThreatGrid::LocationToCell(PlayerLocation);
	const float WantedZ = PlayerLocation.Z + GridDebugZOffset;

	// LE POINT DE LA CHOSE : les traits sont persistants et le quadrillage est ancré dans le
	// MONDE, pas sur le joueur. Marcher à l'intérieur d'une cellule ne change donc rien à ce
	// qu'il faut afficher — on ne repose des traits qu'en changeant de cellule (ou en changeant
	// franchement d'altitude, sinon le quadrillage resterait au niveau du sol quitté).
	if (bGridDebugHasDrawn
		&& PlayerCell == GridDebugCenter
		&& FMath::Abs(WantedZ - GridDebugLastZ) < GridDebugRedrawZDelta
		&& GridRevision == GridDebugLastRevision)
	{
		return;
	}

	DrawGridDebug(PlayerCell, WantedZ);
}

void AHP_ThreatSubsystem::DrawGridDebug(const FIntPoint& Center, float Z)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// On NE PEUT PAS utiliser DrawDebugLine : DrawDebugHelpers.h est derrière
	// `#if ENABLE_DRAW_DEBUG`, faux en Shipping — or alpakit package en Shipping. Le quadrillage
	// serait compilé en néant dans le jeu et ne s'afficherait que dans l'éditeur. Le line batcher
	// est le canal que DrawDebugLine utilise en interne, et lui n'est pas conditionné.
	// (Même contrainte, même solution que UHP_TurretComponent::DrawTracer.)
	//
	// Batcher PERSISTANT et non `World` : un trait de durée de vie nulle n'expire jamais
	// (ULineBatchComponent::TickComponent ne décrémente que `RemainingLifeTime > 0`). On pose
	// donc le quadrillage UNE fois et il reste à l'écran — pas de réémission par seconde, pas de
	// clignotement à compenser par un recouvrement de durées de vie.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
	if (!Batcher)
	{
		return;
	}

	// Ancien quadrillage retiré par son BatchID (et lui seul) avant de poser le nouveau.
	Batcher->ClearBatch(GridDebugBatchId);

	const FIntPoint PlayerCell = Center;
	constexpr float Life = 0.f; // 0 = persistant
	const int32 Radius = FMath::Clamp(GridDebugRadiusCells, 0, 8);

	for (int32 DX = -Radius; DX <= Radius; ++DX)
	{
		for (int32 DY = -Radius; DY <= Radius; ++DY)
		{
			const FIntPoint Cell(PlayerCell.X + DX, PlayerCell.Y + DY);

			const float MinX = Cell.X * FHP_ThreatGrid::CellSizeCm;
			const float MinY = Cell.Y * FHP_ThreatGrid::CellSizeCm;
			const float MaxX = MinX + FHP_ThreatGrid::CellSizeCm;
			const float MaxY = MinY + FHP_ThreatGrid::CellSizeCm;

			// La couleur porte UNE information : la menace de la cellule. Elle ne sert plus à
			// repérer le joueur — ses parois pleine hauteur le font déjà, et de plus loin.
			const FHP_ThreatCell* Data = Grid.Find(Cell);
			const FLinearColor Color = GridDebugColorFor(Data);

			// Anneau horizontal de la cellule, à une altitude donnée.
			auto DrawRing = [&](float RingZ)
			{
				const FVector C00(MinX, MinY, RingZ);
				const FVector C10(MaxX, MinY, RingZ);
				const FVector C11(MaxX, MaxY, RingZ);
				const FVector C01(MinX, MaxY, RingZ);

				Batcher->DrawLine(C00, C10, Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
				Batcher->DrawLine(C10, C11, Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
				Batcher->DrawLine(C11, C01, Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
				Batcher->DrawLine(C01, C00, Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
			};

			if (Cell == PlayerCell)
			{
				// LA cellule courante : de vraies PAROIS, comme les bords de chunk de Minecraft.
				// Quatre montants pleine hauteur plus des anneaux réguliers — c'est l'empilement
				// des anneaux qui fait lire un mur plutôt que quatre traits isolés.
				//
				// Une colonne est de hauteur infinie : on en dessine une tranche autour du joueur,
				// assez haute pour qu'on n'en sorte pas en construisant normalement. C'est ce qui
				// remplace l'ancien carré plat posé aux pieds, qui se reposait dès qu'on montait.
				const float BottomZ = Z - FMath::Max(GridDebugWallBelow, 0.f);
				const float TopZ    = Z + FMath::Max(GridDebugWallAbove, 0.f);

				const FVector Corners[4] = {
					FVector(MinX, MinY, 0.f), FVector(MaxX, MinY, 0.f),
					FVector(MaxX, MaxY, 0.f), FVector(MinX, MaxY, 0.f)
				};
				for (const FVector& Corner : Corners)
				{
					Batcher->DrawLine(
						FVector(Corner.X, Corner.Y, BottomZ),
						FVector(Corner.X, Corner.Y, TopZ),
						Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
				}

				const float Spacing = FMath::Max(GridDebugRingSpacing, 100.f);
				for (float RingZ = BottomZ; RingZ <= TopZ + KINDA_SMALL_NUMBER; RingZ += Spacing)
				{
					DrawRing(RingZ);
				}
			}
			else
			{
				// Cellules voisines : au sol seulement. Les entourer toutes de parois pleine
				// hauteur rendrait la scène illisible — c'est aussi ce que fait Minecraft, qui
				// n'habille que le chunk courant.
				DrawRing(Z);

				if (GridDebugPostHeight > 0.f)
				{
					const FVector Base(MinX, MinY, Z);
					Batcher->DrawLine(Base, Base + FVector(0.f, 0.f, GridDebugPostHeight),
						Color, SDPG_World, GridDebugThickness, Life, GridDebugBatchId);
				}
			}
		}
	}

	GridDebugCenter = Center;
	GridDebugLastZ = Z;
	GridDebugLastRevision = GridRevision;
	bGridDebugHasDrawn = true;
}

float AHP_ThreatSubsystem::GetThreatAtLocation(const FVector& Location) const
{
	// Modèle "Global + pression locale" : la grille existe (#15/#16) mais n'est pas encore lue
	// ici — la menace locale (valeur de cellule + flou 3×3) est la carte #19.
	return CurrentThreat;
}

void AHP_ThreatSubsystem::RecomputeThreat()
{
	// La grille se maintient MÊME quand le calcul auto est coupé. `/threat set 50` fige la valeur
	// globale, pas l'observation du monde : `/threat grid` (#21) et le HUD (#22) doivent rester
	// lisibles pendant qu'on teste avec une menace forcée — c'est précisément là qu'on debugge.
	//
	// Ce n'est PLUS un rescan : les hooks AddBuildable/RemoveBuildable (#17) ont déjà appliqué
	// les deltas, il ne reste qu'à recalculer l'empreinte des cellules touchées. Une partie où
	// rien n'a été construit depuis 2 s ne coûte donc rien du tout.
	RefreshDirtyCells();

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

	// Première grille tout de suite : sans ça, `/threat grid` renvoie « aucune cellule » pendant
	// les deux premières secondes de partie, ce qui ressemble à un bug.
	RebuildGrid();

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
		World->GetTimerManager().ClearTimer(GridDebugTimerHandle);
	}

	// Les traits sont persistants : sans ce nettoyage ils survivraient au subsystem.
	ClearGridDebugLines();
	Super::EndPlay(EndPlayReason);
}
