#include "Threat/HP_ThreatSubsystem.h"

#include "Core/HP_ModConfiguration.h"
#include "Debug/HP_DebugHud.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "TimerManager.h"
#include "Subsystem/SubsystemActorManager.h"

#include "FGBuildableSubsystem.h"
#include "FGGameState.h"
#include "Buildables/FGBuildable.h"
#include "Buildables/FGBuildableFactory.h"
#include "FGPowerInfoComponent.h"
#include "Components/LineBatchComponent.h"
#include "GameFramework/Pawn.h"
#include "Kismet/GameplayStatics.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPThreat, Log, All);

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

	// 1) et 2) LA GRILLE EST LA SOURCE, LE GLOBAL EN EST LA SOMME (décision de roadmap).
	//
	// Avant : un `GetAllBuildablesRef().Num()` complet plus une sonde des IDs de circuit de 0 à
	// 1024 — deux parcours indépendants, refaits toutes les 2 s, qui pouvaient diverger de la
	// grille sans que rien ne le signale. Maintenant on additionne des cellules déjà tenues à
	// jour par le tourniquet (#18) : un seul système, et un coût qui suit le nombre de CELLULES
	// (quelques centaines) au lieu du nombre de bâtiments (des dizaines de milliers).
	for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Grid.GetCells())
	{
		Out.NumBuildings += Pair.Value.NumBuildables;
		Out.PowerConsumedMW += Pair.Value.PowerActiveMW;
	}

	// 3) Durée de partie (secondes -> heures). SEUL terme qui reste purement global : le temps de
	//    jeu n'appartient à aucun endroit de la carte, on ne peut pas l'imputer à une cellule.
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

		Cell.Buildables.Add(Buildable);
		Cell.NumBuildables += 1;
		Cell.NoteZ(Location.Z);
		Cell.PowerNominalMW += GetBuildableNominalPowerMW(Buildable);
		Cell.PowerActiveMW += GetBuildableActivePowerMW(Buildable);
	}

	// Le balayage en cours pointait sur l'ancienne map : on le repart de zéro.
	SweepKeys.Reset();
	SweepIndex = 0;
	DirtyQueue.Reset();

	// Empreinte par cellule : mêmes coefficients que le global, pour que #20 puisse faire du
	// global la SOMME de la grille sans qu'aucun des deux ne dérive. Le temps de jeu reste
	// volontairement hors cellule : il n'appartient à aucun endroit de la carte.
	for (TPair<FIntPoint, FHP_ThreatCell>& Pair : Grid.GetCellsMutable())
	{
		FHP_ThreatCell& Cell = Pair.Value;
		Cell.Footprint = Cell.NumBuildables * WeightBuildings + Cell.PowerActiveMW * WeightPowerMW;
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

float AHP_ThreatSubsystem::GetBuildableActivePowerMW(const AFGBuildable* Buildable)
{
	const AFGBuildableFactory* Factory = Cast<AFGBuildableFactory>(Buildable);
	if (!Factory || !Factory->RunsOnPower() || !Factory->IsProducing())
	{
		return 0.f;
	}

	// `GetActualConsumption()` et pas `GetTargetConsumption()` : la cible est ce que la machine
	// DEMANDE, l'actuelle est ce qu'elle obtient. Sur un réseau en surcharge (fusible sauté,
	// batteries vides), toute l'usine demande et ne reçoit rien — c'est exactement le moment où
	// la menace doit refléter une usine à l'arrêt, pas une usine fantôme qui tourne à plein.
	if (const UFGPowerInfoComponent* PowerInfo = Factory->GetPowerInfo())
	{
		return PowerInfo->GetActualConsumption();
	}

	return 0.f;
}

void AHP_ThreatSubsystem::OnBuildableAdded(AFGBuildable* Buildable)
{
	if (!IsValid(Buildable))
	{
		return;
	}

	const FVector Location = Buildable->GetActorLocation();
	const FIntPoint Key = FHP_ThreatGrid::LocationToCell(Location);
	FHP_ThreatCell& Cell = Grid.FindOrAdd(Key);

	Cell.Buildables.Add(Buildable);

	// Delta immédiat pour que `/threat grid` soit juste tout de suite, sans attendre le
	// tourniquet ; celui-ci repassera derrière avec le calcul exact (conso réelle comprise).
	Cell.NumBuildables += 1;
	Cell.PowerNominalMW += GetBuildableNominalPowerMW(Buildable);
	Cell.NoteZ(Location.Z);

	if (!Cell.bDirty)
	{
		Cell.bDirty = true;
		DirtyQueue.Add(Key);
	}
}

void AHP_ThreatSubsystem::OnBuildableRemoved(AFGBuildable* Buildable)
{
	if (!IsValid(Buildable))
	{
		return;
	}

	const FVector Location = Buildable->GetActorLocation();
	const FIntPoint Key = FHP_ThreatGrid::LocationToCell(Location);
	FHP_ThreatCell* Cell = Grid.Find(Key);
	if (!Cell)
	{
		// Bâtiment retiré d'une cellule qu'on ne connaît pas : possible si le mod a été ajouté à
		// une partie en cours et que ce bâtiment est antérieur à la grille. On ignore — le
		// RebuildGrid() du BeginPlay a normalement déjà tout remis d'aplomb.
		return;
	}

	Cell->Buildables.RemoveSingleSwap(Buildable);

	Cell->NumBuildables = FMath::Max(0, Cell->NumBuildables - 1);
	Cell->PowerNominalMW = FMath::Max(0.f, Cell->PowerNominalMW - GetBuildableNominalPowerMW(Buildable));

	if (!Cell->bDirty)
	{
		Cell->bDirty = true;
		DirtyQueue.Add(Key);
	}

	// MinZ/MaxZ n'est PAS corrigé ici — on ne peut pas connaître la deuxième altitude la plus
	// haute sans reparcourir la colonne. C'est précisément ce que fait `RefreshCell()` au passage
	// du tourniquet, qui recalcule l'étendue exacte depuis l'index. L'approximation ne dure donc
	// plus jusqu'au prochain rebuild, mais au plus le temps d'un passage.
}

void AHP_ThreatSubsystem::RefreshCell(FHP_ThreatCell& Cell)
{
	// Recalcul EXACT depuis l'index, et pas par accumulation de deltas. C'est ce qui répare la
	// limite de #17 : `MaxZ` peut enfin redescendre quand on démonte l'étage du haut, puisqu'on
	// reparcourt ce qui reste au lieu de deviner.
	Cell.ResetAccumulators();

	for (int32 Index = Cell.Buildables.Num() - 1; Index >= 0; --Index)
	{
		const AFGBuildable* Buildable = Cell.Buildables[Index].Get();
		if (!IsValid(Buildable))
		{
			// Bâtiment détruit sans passer par RemoveBuildable (fin de partie, streaming) : le
			// tourniquet fait le ménage au passage, personne d'autre n'a à s'en soucier.
			Cell.Buildables.RemoveAtSwap(Index);
			continue;
		}

		const FVector Location = Buildable->GetActorLocation();
		Cell.NumBuildables += 1;
		Cell.NoteZ(Location.Z);
		Cell.PowerNominalMW += GetBuildableNominalPowerMW(Buildable);
		Cell.PowerActiveMW += GetBuildableActivePowerMW(Buildable);
	}

	// L'empreinte pèse la conso RÉELLE : une usine à l'arrêt faute de minerai fait moins de bruit
	// qu'une usine qui tourne. La conso nominale reste stockée à côté, pour l'affichage et pour
	// comprendre l'écart entre les deux.
	Cell.Footprint = Cell.NumBuildables * WeightBuildings + Cell.PowerActiveMW * WeightPowerMW;
	Cell.bDirty = false;
}

void AHP_ThreatSubsystem::RefreshTick()
{
	const float Interval = FMath::Max(RefreshTickInterval, 0.05f);
	const int32 Budget = FMath::Max(1, FMath::CeilToInt(CellsPerSecond * Interval));

	int32 Processed = 0;
	bool bChanged = false;

	// 1) Les cellules salies d'abord : un bâtiment vient d'apparaître ou de disparaître, c'est
	//    l'information la plus périssable.
	while (Processed < Budget && DirtyQueue.Num() > 0)
	{
		const FIntPoint Key = DirtyQueue[0];
		DirtyQueue.RemoveAt(0, 1, EAllowShrinking::No);

		if (FHP_ThreatCell* Cell = Grid.Find(Key))
		{
			// Déjà traitée par le balayage de fond entre-temps : la file peut contenir des
			// doublons, `bDirty` fait foi.
			if (Cell->bDirty)
			{
				RefreshCell(*Cell);
				bChanged = true;
				++Processed;
			}
		}
	}

	// 2) Puis le balayage de fond, qui rattrape ce qu'aucun hook ne peut signaler : une machine
	//    qui s'arrête faute d'ingrédients ne « change » rien au monde, mais change la menace.
	while (Processed < Budget)
	{
		if (!SweepKeys.IsValidIndex(SweepIndex))
		{
			// Tour terminé : on repart d'un instantané frais des clés. Un instantané et pas une
			// itération directe de la TMap, parce qu'entre deux ticks la map peut avoir grandi
			// ou rétréci — un itérateur gardé d'un tick à l'autre serait invalide.
			SweepKeys.Reset();
			Grid.GetCells().GenerateKeyArray(SweepKeys);
			SweepIndex = 0;

			if (SweepKeys.Num() == 0)
			{
				break; // grille vide : rien à balayer, on ne boucle pas dans le vide
			}
		}

		const FIntPoint Key = SweepKeys[SweepIndex++];
		if (FHP_ThreatCell* Cell = Grid.Find(Key))
		{
			RefreshCell(*Cell);
			bChanged = true;
			++Processed;
		}
	}

	if (bChanged)
	{
		// Les colonnes vidées de tout bâtiment sortent de la map : le stockage reste creux même
		// après qu'un joueur a démonté une base entière.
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

float AHP_ThreatSubsystem::GetLocalFootprint(const FVector& Location) const
{
	const FIntPoint Center = FHP_ThreatGrid::LocationToCell(Location);

	// Noyau 3×3 pondéré : le centre pèse 4, les côtés 2, les diagonales 1 (somme = 16). Une
	// approximation de gaussienne, la plus simple qui ne privilégie pas les axes.
	static constexpr int32 Kernel[3][3] = {
		{ 1, 2, 1 },
		{ 2, 4, 2 },
		{ 1, 2, 1 }
	};

	float Weighted = 0.f;
	float TotalWeight = 0.f;

	for (int32 DX = -1; DX <= 1; ++DX)
	{
		for (int32 DY = -1; DY <= 1; ++DY)
		{
			const float Weight = static_cast<float>(Kernel[DX + 1][DY + 1]);
			TotalWeight += Weight;

			// On divise par le poids TOTAL, cellules absentes comprises. C'est voulu : une usine
			// isolée voit sa valeur atténuée sur ses bords, et la pression décroît doucement en
			// s'en éloignant au lieu de tomber d'un coup au premier pas hors de la cellule.
			// Ne diviser que par le poids des cellules existantes annulerait exactement le
			// lissage là où on en a besoin — à la frontière.
			if (const FHP_ThreatCell* Cell = Grid.Find(FIntPoint(Center.X + DX, Center.Y + DY)))
			{
				Weighted += Weight * Cell->Footprint;
			}
		}
	}

	return (TotalWeight > 0.f) ? (Weighted / TotalWeight) : 0.f;
}

float AHP_ThreatSubsystem::GetThreatAtLocation(const FVector& Location) const
{
	// Modèle "Global + pression locale" de la roadmap, littéralement : le global est le SOCLE
	// (l'avancement du joueur, ressenti partout) et la grille ajoute la SURCHARGE là où il pèse.
	// Pas de double comptage à craindre : le global est une valeur inertielle bornée à MaxThreat,
	// la locale une empreinte de cellule — deux grandeurs différentes, pas la même comptée deux fois.
	const float Local = GetLocalFootprint(Location) * WeightLocalPressure;
	return FMath::Clamp(CurrentThreat + Local, 0.f, MaxThreat);
}

void AHP_ThreatSubsystem::RecomputeThreat()
{
	// La grille ne se maintient plus ici : elle a son propre tourniquet (#18), à son propre
	// rythme. Séparer les deux est le point de la carte — la menace globale se recalcule à
	// intervalle fixe, la grille se rafraîchit à débit constant, et l'une n'impose plus sa
	// cadence à l'autre.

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

void AHP_ThreatSubsystem::ApplyConfig()
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		// Read() a déjà logué la raison. On garde les valeurs par défaut du C++.
		return;
	}

	UE_LOG(LogHPThreat, Log, TEXT("Config appliquee : MaxThreat %.1f -> %.1f, Rise %.1f -> %.1f, Fall %.1f -> %.1f"),
		MaxThreat, Config.Threat.MaxThreat,
		ThreatRiseRate, Config.Threat.ThreatRiseRate,
		ThreatFallRate, Config.Threat.ThreatFallRate);

	MaxThreat = Config.Threat.MaxThreat;
	ThreatRiseRate = Config.Threat.ThreatRiseRate;
	ThreatFallRate = Config.Threat.ThreatFallRate;
	WeightBuildings = Config.Threat.WeightBuildings;
	WeightPowerMW = Config.Threat.WeightPowerMW;
	WeightPlaytimeHours = Config.Threat.WeightPlaytimeHours;
}

void AHP_ThreatSubsystem::BeginPlay()
{
	Super::BeginPlay();

	// Avant tout le reste : la config du joueur écrase les valeurs par défaut du code.
	ApplyConfig();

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

	// Section « threat » du HUD de debug (#22). Le subsystem se DÉCLARE au HUD ; le HUD ne
	// connaît pas la menace. C'est ce qui permettra aux nids d'ajouter la leur sans toucher
	// une ligne du HUD.
	FHP_DebugHud::RegisterSection(TEXT("threat"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			Out.Add(FString::Printf(TEXT("global   %6.1f / %.0f   (auto %s)"),
				CurrentThreat, MaxThreat, bAutoCompute ? TEXT("on") : TEXT("off")));

			// Menace RESSENTIE là où est le joueur, avec ses deux termes : c'est le chiffre que
			// les nids liront, donc celui qu'il faut pouvoir regarder monter en construisant.
			FVector PlayerLocation = FVector::ZeroVector;
			bool bHasPlayer = false;
			if (const UWorld* World = GetWorld())
			{
				if (const APawn* Pawn = UGameplayStatics::GetPlayerPawn(World, 0))
				{
					PlayerLocation = Pawn->GetActorLocation();
					bHasPlayer = true;
				}
			}

			if (bHasPlayer)
			{
				const FIntPoint Cell = FHP_ThreatGrid::LocationToCell(PlayerLocation);
				const float Local = GetLocalFootprint(PlayerLocation) * WeightLocalPressure;
				Out.Add(FString::Printf(TEXT("ici      %6.1f   = global + local %.1f"),
					GetThreatAtLocation(PlayerLocation), Local));

				if (const FHP_ThreatCell* Data = Grid.Find(Cell))
				{
					Out.Add(FString::Printf(TEXT("cellule  (%d,%d)  %d bat  %.0f/%.0f MW  emp %.2f"),
						Cell.X, Cell.Y, Data->NumBuildables,
						Data->PowerActiveMW, Data->PowerNominalMW, Data->Footprint));
				}
				else
				{
					Out.Add(FString::Printf(TEXT("cellule  (%d,%d)  vide"), Cell.X, Cell.Y));
				}
			}

			Out.Add(FString::Printf(TEXT("grille   %d cellules  |  file %d  |  rev %u"),
				Grid.NumCells(), DirtyQueue.Num(), GridRevision));
		}));

	// Tourniquet de la grille : son propre timer, indépendant de celui de la menace globale.
	const float Interval = FMath::Max(RefreshTickInterval, 0.05f);
	GetWorld()->GetTimerManager().SetTimer(
		RefreshTimerHandle, this, &AHP_ThreatSubsystem::RefreshTick,
		Interval, /*bLoop=*/true, /*FirstDelay=*/Interval);
}

void AHP_ThreatSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(RecomputeTimerHandle);
		World->GetTimerManager().ClearTimer(RefreshTimerHandle);
		World->GetTimerManager().ClearTimer(GridDebugTimerHandle);
	}

	// Les traits sont persistants : sans ce nettoyage ils survivraient au subsystem.
	ClearGridDebugLines();

	// Le HUD est statique et survit au monde : sans ça, son délégué pointerait sur un acteur mort.
	FHP_DebugHud::UnregisterSection(TEXT("threat"));
	Super::EndPlay(EndPlayReason);
}
