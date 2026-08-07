#include "Waves/HP_WaveSubsystem.h"

#include "Debug/HP_DebugHud.h"
#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"
#include "Siege/HP_BuildingHealthComponent.h"
#include "Siege/HP_SiegeComponent.h"
#include "Siege/HP_SiegeSubsystem.h"
#include "Threat/HP_ThreatSubsystem.h"

#include "Buildables/FGBuildable.h"

#include "FGCharacterBase.h"
#include "FGPlayerController.h"

#include "Components/LineBatchComponent.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Subsystem/SubsystemActorManager.h"
#include "TimerManager.h"

namespace
{
	/**
	 * Direction en boussole d'un point vers un autre, en français.
	 *
	 * SANS DIRECTION, L'ALERTE NE SERT À RIEN (#51). « Une attaque arrive » sans dire d'où revient à
	 * dire « quelque part, quelque chose » : le joueur ne peut rien en faire, et une alerte dont on
	 * ne peut rien faire finit par ne plus être lue. Huit secteurs de 45° suffisent — c'est ce qu'un
	 * joueur peut relier à sa boussole sans réfléchir.
	 *
	 * Repère d'Unreal : +X = nord, +Y = est.
	 */
	FString CompassDirection(const FVector& From, const FVector& To)
	{
		const FVector Delta = To - From;
		if (Delta.SizeSquared2D() <= KINDA_SMALL_NUMBER)
		{
			return TEXT("ici");
		}

		// Atan2(Y, X) : 0° = plein nord, croissant vers l'est.
		float Degrees = FMath::RadiansToDegrees(FMath::Atan2(Delta.Y, Delta.X));
		if (Degrees < 0.f)
		{
			Degrees += 360.f;
		}

		static const TCHAR* Names[] = {
			TEXT("nord"), TEXT("nord-est"), TEXT("est"), TEXT("sud-est"),
			TEXT("sud"), TEXT("sud-ouest"), TEXT("ouest"), TEXT("nord-ouest")
		};

		// +22.5 pour que chaque nom soit CENTRÉ sur sa direction et non calé à sa borne basse :
		// sans ce décalage, un cap de 0° (plein nord) tomberait à la frontière de deux secteurs.
		const int32 Index = static_cast<int32>(FMath::Fmod(Degrees + 22.5f, 360.f) / 45.f);
		return Names[FMath::Clamp(Index, 0, 7)];
	}
}

AHP_WaveSubsystem* AHP_WaveSubsystem::Get(const UObject* WorldContext)
{
	if (!GEngine || !WorldContext)
	{
		return nullptr;
	}

	if (UWorld* World = GEngine->GetWorldFromContextObject(WorldContext, EGetWorldErrorMode::ReturnNull))
	{
		if (USubsystemActorManager* Manager = World->GetSubsystem<USubsystemActorManager>())
		{
			return Manager->GetSubsystemActor<AHP_WaveSubsystem>();
		}
	}
	return nullptr;
}

void AHP_WaveSubsystem::BeginPlay()
{
	Super::BeginPlay();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().SetTimer(
			TickTimerHandle, this, &AHP_WaveSubsystem::TickWaves,
			FMath::Max(TickInterval, 0.1f), /*bLoop=*/true);
	}

	// L'ALERTE DE #51 COMMENCE ICI. Le vrai widget demandera un passage éditeur ; la section de HUD,
	// elle, ne demande aucun asset et dit déjà tout ce qui compte : qu'une attaque a commencé, d'où
	// elle vient, ce qu'il en reste. Le fournisseur est appelé à chaque frame de Slate, d'où le
	// cache rempli une fois par tour de timer.
	FHP_DebugHud::RegisterSection(TEXT("waves"), FHP_DebugSectionDelegate::CreateWeakLambda(
		this, [this](TArray<FString>& Out)
		{
			Out.Append(WaveHudCache);
		}));
}

void AHP_WaveSubsystem::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	FHP_DebugHud::UnregisterSection(TEXT("waves"));

	// Traits PERSISTANTS : sans ce nettoyage ils survivraient au monde et se retrouveraient dans la
	// partie suivante. Même précaution que le calque des nids.
	ClearWaveDebugLines();

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(TickTimerHandle);
		World->GetTimerManager().ClearTimer(DebugTimerHandle);
	}

	Super::EndPlay(EndPlayReason);
}

// --- Lancement ---------------------------------------------------------------

AHP_Wave* AHP_WaveSubsystem::LaunchWave(UHP_NestComponent* Nest, const FVector& TargetLocation, int32 Count)
{
	if (!Nest)
	{
		return nullptr;
	}

	// La clé est lue MAINTENANT, tant que le nid est là. Une fois partie, la vague ne doit plus
	// jamais avoir besoin du composant : il meurt avec sa cellule.
	const FName NestKey = AHP_NestDirector::MakeNestKey(Nest->GetOwner());
	return LaunchWaveFrom(Nest->GetNestLocation(), NestKey, TargetLocation, Count);
}

AHP_Wave* AHP_WaveSubsystem::LaunchWaveFrom(const FVector& Origin, FName NestKey, const FVector& TargetLocation, int32 Count)
{
	UWorld* World = GetWorld();
	if (!World || !HasAuthority() || Count <= 0)
	{
		return nullptr;
	}

	if (ActiveWaves.Num() >= MaxActiveWaves)
	{
		return nullptr;
	}

	// ⚠️ NI `Owner` NI `OverrideLevel` — c'est CE spawn nu qui place la vague dans le PersistentLevel
	// et la fait survivre au déchargement de la cellule dont elle part. Voir l'en-tête d'AHP_Wave :
	// donner le nid comme Owner la ferait détruire avec sa cellule.
	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

	AHP_Wave* Wave = World->SpawnActor<AHP_Wave>(
		AHP_Wave::StaticClass(), Origin, FRotator::ZeroRotator, SpawnParams);
	if (!Wave)
	{
		return nullptr;
	}

	// GARDE-FOU CONTRE UNE PANNE MUETTE. Un acteur sans composant racine ignore la position qu'on
	// lui donne et se déclare à (0,0,0), sans erreur ni avertissement — on l'a payé une fois. Ce
	// test ne coûte rien et transforme « la vague n'avance pas, va comprendre » en une ligne de log.
	if (!Wave->GetActorLocation().Equals(Origin, 100.f))
	{
		UE_LOG(LogTemp, Error,
			TEXT("[HostilePlanet] vague spawnee en (%.0f, %.0f, %.0f) au lieu de (%.0f, %.0f, %.0f) — composant racine manquant ?"),
			Wave->GetActorLocation().X, Wave->GetActorLocation().Y, Wave->GetActorLocation().Z,
			Origin.X, Origin.Y, Origin.Z);
	}

	Wave->NestKey = NestKey;
	Wave->OriginLocation = Origin;
	Wave->TargetLocation = TargetLocation;
	Wave->TargetCell = FHP_ThreatGrid::LocationToCell(TargetLocation);
	Wave->Count = Count;
	Wave->InitialCount = Count;
	Wave->Strength = AbstractDamagePerCreaturePerSecond;
	Wave->StartTime = World->GetTimeSeconds();
	Wave->State = EHP_WaveState::Traveling;

	ActiveWaves.Add(Wave);

	// L'alerte part au DÉPART et pas à l'arrivée : le temps de trajet EST le temps de réaction du
	// joueur. Prévenir à l'arrivée ne lui laisserait rien à décider.
	RefreshHudCache();

	UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague lancee : %d creatures, %s, %.0f m a parcourir"),
		Count, *CompassDirection(Origin, TargetLocation), Wave->GetRemainingDistance() / 100.f);

	return Wave;
}

int32 AHP_WaveSubsystem::KillAllWaves()
{
	int32 Killed = 0;
	for (AHP_Wave* Wave : ActiveWaves)
	{
		if (IsValid(Wave) && Wave->State != EHP_WaveState::Finished)
		{
			Wave->Finish(EHP_WaveOutcome::Cancelled);
			++Killed;
		}
	}

	PruneFinishedWaves();
	RefreshHudCache();
	return Killed;
}

// --- Le tourniquet -----------------------------------------------------------

void AHP_WaveSubsystem::TickWaves()
{
	if (!HasAuthority())
	{
		return;
	}

	const float DeltaSeconds = FMath::Max(TickInterval, 0.1f);

	// Copie du tableau : une vague peut se matérialiser ou se terminer pendant le parcours, ce qui
	// touche `ActiveWaves`. Itérer dessus directement invaliderait l'itérateur.
	TArray<TObjectPtr<AHP_Wave>> Snapshot = ActiveWaves;
	for (AHP_Wave* Wave : Snapshot)
	{
		if (!IsValid(Wave))
		{
			continue;
		}

		switch (Wave->State)
		{
		case EHP_WaveState::Traveling:    TickTraveling(Wave, DeltaSeconds); break;
		case EHP_WaveState::Resolving:    TickResolving(Wave, DeltaSeconds); break;
		case EHP_WaveState::Materialized: TickMaterialized(Wave); break;
		default: break;
		}
	}

	PruneFinishedWaves();
	RefreshHudCache();
}

void AHP_WaveSubsystem::TickTraveling(AHP_Wave* Wave, float DeltaSeconds)
{
	// INTERCEPTION — le joueur est allé AU-DEVANT de la vague.
	//
	// ⚠️ La condition n'est pas « un joueur est à moins de MaterializeDistance », mais « un joueur
	// est à moins de MaterializeDistance ET plus près de la vague que ne l'est sa cible ». La
	// nuance est tout sauf cosmétique : la cible d'une vague est le chunk le plus chargé en menace,
	// c'est-à-dire la BASE du joueur, c'est-à-dire là où il se tient la plupart du temps. Sans la
	// seconde moitié de la condition, il remplit la première en permanence et toute vague se
	// matérialise 150 m avant d'arriver — donc jamais sur le chunk visé, qui est pourtant le seul
	// endroit où elle a une raison d'être.
	//
	// Comparer les deux distances sépare proprement les deux situations : à destination, elles sont
	// égales (rien ne se déclenche) ; en allant à sa rencontre, on devient strictement plus proche.
	const float ToTargetBefore = Wave->GetRemainingDistance();
	const float ToPlayer = GetDistanceToNearestPlayer(Wave->GetActorLocation());
	if (ToPlayer >= 0.f && ToPlayer <= MaterializeDistance && ToPlayer < ToTargetBefore)
	{
		UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague interceptee a %.0f m du joueur (cible encore a %.0f m)"),
			ToPlayer / 100.f, ToTargetBefore / 100.f);
		Materialize(Wave);
		return;
	}

	Wave->AdvanceBy(WaveSpeed * DeltaSeconds);
	const float ToTarget = Wave->GetRemainingDistance();

	// APPROCHE FINALE — les créatures naissent EN AMONT et finissent à pied.
	//
	// C'est ce qui fait la différence entre une attaque et une apparition. Matérialiser au centre du
	// chunk pose les créatures au milieu de l'usine : pas d'approche, pas de direction, rien à voir
	// venir. À 80 m, on les voit arriver, on a le temps de se retourner, et la marche d'approche
	// raconte d'où vient l'attaque — ce que le trajet hors champ a mis des minutes à établir.
	if (ToTarget <= MaterializeStandoff && IsPlayerNear(Wave->TargetLocation, MaterializeDistance))
	{
		UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague en approche finale : materialisation a %.0f m de la cible"),
			ToTarget / 100.f);
		Materialize(Wave);
		return;
	}

	// ARRIVÉE sans personne pour la voir : l'assaut a lieu quand même, en nombres.
	if (ToTarget <= ArrivalRadius)
	{
		Wave->SetActorLocation(Wave->TargetLocation);
		Wave->State = EHP_WaveState::Resolving;
	}
}

void AHP_WaveSubsystem::TickResolving(AHP_Wave* Wave, float DeltaSeconds)
{
	// Le joueur peut rentrer EN COURS d'assaut abstrait : il doit alors trouver les créatures
	// restantes sur place, pas une base déjà démolie. C'est tout l'intérêt d'une résolution qui
	// dure au lieu de se faire d'un coup à l'arrivée.
	//
	// Même règle qu'en voyage, sur la position de la vague — ici elle est arrivée, donc confondue
	// avec sa cible. Une seule règle pour les deux états : c'est ce qui évite le retour du bug
	// corrigé dans TickTraveling.
	if (IsPlayerNear(Wave->GetActorLocation(), MaterializeDistance))
	{
		Materialize(Wave);
		return;
	}

	// 1) LES DÉFENSES TAPENT D'ABORD. À ce stade il n'y en a aucune : c'est ici que #57 branchera
	//    les tourelles (« combien de créatures cette cellule abat-elle par seconde ? »). L'étape
	//    existe déjà vide parce que sans elle, la résolution abstraite serait une simple pluie de
	//    dégâts sur les bâtiments — et un joueur qui pose dix tourelles puis s'éloigne rentrerait
	//    avec sa base démolie ET ses défenses inutiles. Modéliser LES DEUX camps est la décision
	//    structurante de #50, même quand un des deux vaut zéro.
	const int32 KilledByDefenses = 0;
	if (KilledByDefenses > 0)
	{
		Wave->Count = FMath::Max(0, Wave->Count - KilledByDefenses);
		if (Wave->Count <= 0)
		{
			Wave->Finish(EHP_WaveOutcome::Repelled);
			return;
		}
	}

	// 2) LA VAGUE TAPE. Elle choisit sa cible avec EXACTEMENT la règle du siège (#47) : production
	//    d'abord, jamais les convoyeurs ni le HUB. Réutiliser `GetTargetPriority` et non réécrire
	//    un tri « équivalent » est ce qui empêche la divergence de nature entre les deux modes —
	//    le risque que #50 signalait comme le plus coûteux du système.
	int32 Candidates = 0;
	AActor* Target = FindAbstractTarget(Wave->TargetCell, Candidates);

	if (!Target)
	{
		// Plus rien à casser (cellule vide, tout déjà hors service, ou usine démontée entre-temps).
		// Sans ce cas, une vague resterait en `Resolving` pour toujours — et l'alerte avec elle.
		UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague : rien a casser en cellule (%d,%d)"),
			Wave->TargetCell.X, Wave->TargetCell.Y);
		Wave->Finish(EHP_WaveOutcome::NothingLeft);
		return;
	}

	if (UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Target))
	{
		Health->ApplyDamage(Wave->Strength * Wave->Count * DeltaSeconds);
	}
}

void AHP_WaveSubsystem::TickMaterialized(AHP_Wave* Wave)
{
	// Une vague matérialisée n'a plus d'existence propre : ce sont ses créatures qui portent
	// l'assaut. Elle ne vit plus que pour savoir QUAND il se termine — donc quand fermer l'alerte.
	const int32 Alive = Wave->CountAliveCreatures();
	Wave->Count = Alive;

	if (Alive > 0 || !Wave->HasMaterializedCreatures())
	{
		return;
	}

	// ⚠️ SURSIS AVANT DE CONCLURE. Le siège n'a PAS fini de faire naître ses créatures quand
	// `LaunchAssault` rend la main : elles arrivent une par une, toutes les ~33 ms, et la première
	// est déjà enregistrée. Un tour de timer plus tard, si cette première créature est morte ou a
	// été effacée par le jeu, on comptait zéro vivante avec `bHasSpawned` à vrai — et la vague se
	// déclarait ANÉANTIE alors que l'assaut n'avait jamais eu lieu. C'est ce qui donnait « il essaie
	// de spawner, n'y arrive pas, et la vague se termine ».
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;
	if (Now - Wave->MaterializedTime < MaterializeGraceSeconds)
	{
		return;
	}

	UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague terminee : toutes les creatures sont mortes (%d envoyees)"),
		Wave->InitialCount);
	Wave->Finish(EHP_WaveOutcome::Killed);
}

void AHP_WaveSubsystem::Materialize(AHP_Wave* Wave)
{
	AHP_SiegeSubsystem* Siege = AHP_SiegeSubsystem::Get(this);
	if (!Siege)
	{
		// Ne PAS terminer la vague ici. C'était le comportement d'origine, et il produisait le pire
		// des symptômes : la vague arrivait, ne spawnait rien, et disparaissait « toute seule » —
		// un système qui a l'air de fonctionner tout en ne faisant rien. Un subsystem introuvable
		// est un défaut d'installation, pas une issue de partie : on le dit, fort, et on réessaie.
		UE_LOG(LogTemp, Error, TEXT("[HostilePlanet] materialisation impossible : AHP_SiegeSubsystem introuvable"));
		return;
	}

	// C'EST LE SIÈGE EXISTANT, INCHANGÉ. Tout ce que la vague apporte, c'est l'endroit et le moment
	// où il démarre — et l'effectif, qu'elle porte depuis le départ. Le rappel `RegisterCreature`
	// est le seul ajout : sans lui, personne ne saurait quelles créatures appartiennent à quelle
	// vague, donc quand terminer l'alerte (#51).
	// ⚠️ LA POSITION DE LA VAGUE N'A JAMAIS SUIVI LE TERRAIN. Elle vole en ligne droite à l'altitude
	// de son départ (`AdvanceBy` ne touche qu'à X et Y) : après plusieurs centaines de mètres de
	// relief, elle peut être cent mètres au-dessus du sol ou enfouie dedans. Spawner les créatures
	// là donnerait un assaut invisible — des hogs en chute libre ou coincés dans la roche. On recale
	// donc au sol avant de matérialiser, avec le même trace vertical que `/nest spawn`.
	const FVector SpawnOrigin = ProjectToGround(Wave->GetActorLocation());

	// ⚠️ CAPTURE FAIBLE, ET C'EST INDISPENSABLE. Le spawn du siège est ÉTALÉ (une créature toutes
	// les ~33 ms) : ce rappel survit donc à l'appel, et il peut très bien être invoqué après que la
	// vague a été détruite — `/wave kill` juste après la matérialisation suffit. Capturer le
	// pointeur brut donnerait un pointeur mort, qu'`IsValid()` ne rattrape pas (il déréférence).
	TWeakObjectPtr<AHP_Wave> WeakWave(Wave);
	const int32 Sent = Siege->LaunchAssault(
		SpawnOrigin, Wave->TargetLocation, Wave->Count,
		[WeakWave](AFGCreature* Creature)
		{
			if (AHP_Wave* LiveWave = WeakWave.Get())
			{
				LiveWave->RegisterCreature(Creature);
			}
		});

	if (Sent <= 0)
	{
		// Plafond de créatures atteint (ou classe de créature absente) : la vague attend le tour
		// suivant plutôt que de disparaître — la supprimer perdrait un assaut que le nid a payé.
		//
		// Mais on le DIT, et on compte : une vague qui réessaie indéfiniment sans que rien
		// n'apparaisse est indiscernable d'une vague en panne. `/siege debug` donne le détail du
		// plafond.
		++Wave->FailedMaterializations;
		UE_LOG(LogTemp, Warning,
			TEXT("[HostilePlanet] materialisation refusee par le siege (essai %d) : plafond MaxAlive atteint, ou CreatureClass absente"),
			Wave->FailedMaterializations);
		return;
	}

	Wave->Count = Sent;
	Wave->State = EHP_WaveState::Materialized;
	Wave->MaterializedTime = GetWorld() ? GetWorld()->GetTimeSeconds() : 0.f;

	// Trace explicite : « la vague s'est materialisee ICI ». C'est le premier log a lire quand on ne
	// voit aucune creature — il distingue « elle ne s'est jamais materialisee » de « elle l'a fait,
	// mais ailleurs que la ou tu regardes ».
	UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague materialisee : %d creatures en (%.0f, %.0f, %.0f)"),
		Sent, SpawnOrigin.X, SpawnOrigin.Y, SpawnOrigin.Z);
}

// --- Utilitaires -------------------------------------------------------------

AActor* AHP_WaveSubsystem::FindAbstractTarget(const FIntPoint& Cell, int32& OutCandidates) const
{
	OutCandidates = 0;

	const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	const FHP_ThreatCell* CellData = Threat ? Threat->GetGrid().Find(Cell) : nullptr;
	if (!CellData)
	{
		return nullptr;
	}

	AActor* Target = nullptr;
	int32 BestPriority = MAX_int32;

	for (const TWeakObjectPtr<AFGBuildable>& Weak : CellData->Buildables)
	{
		AFGBuildable* Building = Weak.Get();
		if (!IsValid(Building))
		{
			continue;
		}

		// Priorité du siège (#47) : -1 = jamais attaqué (convoyeurs, tuyaux, HUB).
		const int32 Priority = UHP_SiegeComponent::GetTargetPriority(Building);
		if (Priority < 0)
		{
			continue;
		}

		// Déjà hors service : il n'y a plus rien à lui prendre. Le compter comme candidat ferait
		// tourner une vague indéfiniment sur une usine entièrement à l'arrêt.
		if (UHP_BuildingHealthComponent::GetIntegrityOf(Building) <= 0.f)
		{
			continue;
		}

		++OutCandidates;

		// À priorité égale on garde le premier trouvé : l'ordre de la cellule est stable, donc une
		// vague s'acharne sur la même machine jusqu'à la mettre hors service au lieu d'égratigner
		// toute l'usine. Des dégâts répartis seraient invisibles sur les compteurs du joueur.
		if (Priority < BestPriority)
		{
			BestPriority = Priority;
			Target = Building;
		}
	}

	return Target;
}

FVector AHP_WaveSubsystem::ProjectToGround(const FVector& Location) const
{
	const UWorld* World = GetWorld();
	if (!World)
	{
		return Location;
	}

	// On part de TRÈS haut et on descend TRÈS bas : la vague peut être n'importe où par rapport au
	// sol, y compris dessous (elle a traversé une colline). Un trace court calé sur sa position
	// raterait le terrain dans exactement les cas où on en a besoin.
	FHitResult GroundHit;
	const FVector TraceStart = Location + FVector(0.f, 0.f, 20000.f);
	const FVector TraceEnd = Location - FVector(0.f, 0.f, 20000.f);
	if (World->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, ECC_WorldStatic))
	{
		return GroundHit.ImpactPoint;
	}

	// Aucun sol trouvé (cellule non chargée, trou dans la carte) : on rend la position telle quelle
	// plutôt que d'inventer une altitude. Le spawn du siège a son propre garde-fou de collision.
	return Location;
}

int32 AHP_WaveSubsystem::GetPlayerLocations(TArray<FVector>& OutLocations) const
{
	OutLocations.Reset();

	const UWorld* World = GetWorld();
	if (!World)
	{
		return 0;
	}

	for (auto It = World->GetPlayerControllerIterator(); It; ++It)
	{
		APlayerController* PC = It->Get();
		if (!PC)
		{
			continue;
		}

		// TROIS VOIES, ET C'EST VOULU. `GetPawn()` est le réflexe d'Unreal, mais il renvoie null
		// dans plusieurs états courants de Satisfactory (joueur mort, en véhicule, transition de
		// possession). Le reste du mod n'utilise d'ailleurs jamais `GetPawn()` mais
		// `AFGPlayerController::GetPawnLocation()`, qui sait répondre dans ces cas-là.
		//
		// Une détection de joueur qui échoue silencieusement est particulièrement coûteuse ici :
		// elle ne casse rien visiblement, elle empêche juste toute vague de se matérialiser — la
		// vague arrive, ne spawne pas, et se résout dans le vide.
		if (const APawn* Pawn = PC->GetPawn())
		{
			OutLocations.Add(Pawn->GetActorLocation());
			continue;
		}

		if (const AFGPlayerController* FGPC = Cast<AFGPlayerController>(PC))
		{
			if (const AFGCharacterBase* Character = FGPC->GetControlledCharacter())
			{
				OutLocations.Add(Character->GetActorLocation());
				continue;
			}

			const FVector PawnLocation = FGPC->GetPawnLocation();
			if (!PawnLocation.IsNearlyZero())
			{
				OutLocations.Add(PawnLocation);
			}
		}
	}

	return OutLocations.Num();
}

float AHP_WaveSubsystem::GetDistanceToNearestPlayer(const FVector& Location) const
{
	TArray<FVector> PlayerLocations;
	if (GetPlayerLocations(PlayerLocations) == 0)
	{
		return -1.f; // aucun joueur localisé : -1 et non MAX_flt, pour que l'appelant le voie
	}

	float Best = MAX_flt;
	for (const FVector& PlayerLocation : PlayerLocations)
	{
		Best = FMath::Min(Best, static_cast<float>(FVector::Dist(PlayerLocation, Location)));
	}
	return Best;
}

bool AHP_WaveSubsystem::IsPlayerNear(const FVector& Location, float Distance) const
{
	const float Nearest = GetDistanceToNearestPlayer(Location);
	return Nearest >= 0.f && Nearest <= Distance;
}

void AHP_WaveSubsystem::PruneFinishedWaves()
{
	for (int32 i = ActiveWaves.Num() - 1; i >= 0; --i)
	{
		AHP_Wave* Wave = ActiveWaves[i];
		if (!IsValid(Wave))
		{
			ActiveWaves.RemoveAt(i);
			continue;
		}

		if (Wave->State == EHP_WaveState::Finished)
		{
			UE_LOG(LogTemp, Log, TEXT("[HostilePlanet] vague terminee : %s"), *Wave->GetOutcomeLabel());
			ActiveWaves.RemoveAt(i);
			Wave->Destroy();
		}
	}
}

TArray<FString> AHP_WaveSubsystem::GetWaveReport() const
{
	TArray<FString> Lines;
	const UWorld* World = GetWorld();
	const float Now = World ? World->GetTimeSeconds() : 0.f;

	for (const AHP_Wave* Wave : ActiveWaves)
	{
		if (!IsValid(Wave))
		{
			continue;
		}

		// `cibles` = bâtiments que la vague pourrait taper hors champ dans sa cellule. C'est le
		// chiffre à regarder au test de l'étape 9 : s'il tombe à 0 dès que le joueur s'éloigne,
		// c'est que les buildables SONT déchargés et que la résolution abstraite ne peut pas
		// fonctionner telle quelle. S'il reste stable, l'hypothèse du PersistentLevel est la bonne.
		int32 Candidates = 0;
		FindAbstractTarget(Wave->TargetCell, Candidates);

		Lines.Add(FString::Printf(
			TEXT("%s | %d/%d creatures | %s | reste %.0f m | %d cibles | partie il y a %.0f s"),
			*Wave->GetStateLabel(),
			Wave->Count, Wave->InitialCount,
			*CompassDirection(Wave->OriginLocation, Wave->TargetLocation),
			Wave->GetRemainingDistance() / 100.f,
			Candidates,
			Now - Wave->StartTime));
	}

	return Lines;
}

// --- Calque 3D ---------------------------------------------------------------

void AHP_WaveSubsystem::SetWaveDebugDraw(bool bShow)
{
	bWaveDebugDraw = bShow;

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	if (!bWaveDebugDraw)
	{
		World->GetTimerManager().ClearTimer(DebugTimerHandle);
		ClearWaveDebugLines();
		return;
	}

	WaveDebugTick();

	// Timer de DESSIN, et non de vérification comme pour les nids : une vague se déplace, donc le
	// calque est périmé à chaque frame. Le repeindre est bon marché (quelques dizaines de traits).
	World->GetTimerManager().SetTimer(
		DebugTimerHandle, this, &AHP_WaveSubsystem::WaveDebugTick,
		FMath::Max(DebugRedrawInterval, 0.05f), /*bLoop=*/true);
}

void AHP_WaveSubsystem::ClearWaveDebugLines()
{
	if (UWorld* World = GetWorld())
	{
		if (ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent))
		{
			Batcher->ClearBatch(WaveDebugBatchId);
		}
	}
}

void AHP_WaveSubsystem::WaveDebugTick()
{
	if (bWaveDebugDraw)
	{
		DrawWaveDebug();
	}
}

void AHP_WaveSubsystem::DrawWaveDebug()
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// ⚠️ PAS `DrawDebugLine` : son corps entier est derrière `#if !UE_BUILD_SHIPPING`, et Alpakit
	// package en Shipping. L'appel compilerait, ne ferait rien, et on chercherait longtemps. Le
	// batcher persistant, lui, existe dans tous les builds — même piège, même parade que le HUD.
	ULineBatchComponent* Batcher = World->GetLineBatcher(UWorld::ELineBatcherType::WorldPersistent);
	if (!Batcher)
	{
		return;
	}

	Batcher->ClearBatch(WaveDebugBatchId);

	constexpr float Life = 0.f;

	for (const AHP_Wave* Wave : ActiveWaves)
	{
		if (!IsValid(Wave))
		{
			continue;
		}

		// La couleur DIT L'ÉTAT, pour n'avoir pas à lire `/wave list` en même temps qu'on regarde
		// le ciel : bleu = elle voyage, rouge = elle démolit à distance, orange = elle est devenue
		// des créatures.
		FLinearColor Color;
		switch (Wave->State)
		{
		case EHP_WaveState::Traveling:    Color = FLinearColor(0.1f, 0.6f, 1.f); break;
		case EHP_WaveState::Resolving:    Color = FLinearColor(1.f, 0.1f, 0.1f); break;
		case EHP_WaveState::Materialized: Color = FLinearColor(1.f, 0.55f, 0.f); break;
		default:                          Color = FLinearColor::White; break;
		}

		const FVector Location = Wave->GetActorLocation();
		const FVector Ground = ProjectToGround(Location);

		// 1) LE MÂT. Depuis le SOL sous la vague et non depuis la vague : celle-ci vole à altitude
		//    constante et peut se retrouver sous le terrain, où un trait serait invisible. Partir du
		//    sol garantit qu'on voit toujours quelque chose, et où ça touche le décor.
		Batcher->DrawLine(Ground, Ground + FVector(0.f, 0.f, DebugMastHeight),
			Color, SDPG_World, DebugThickness, Life, WaveDebugBatchId);

		// 2) LE CERCLE D'INTERCEPTION, en gris et fin — parce que c'est le seuil SECONDAIRE, et
		//    qu'il ne s'applique que si le joueur est plus près de la vague que ne l'est sa cible.
		//    Le dessiner comme le seuil principal (ce que faisait la première version) laissait
		//    croire qu'une vague se matérialise dès qu'on entre dans ce grand cercle, alors qu'à
		//    destination il ne déclenche jamais.
		const FLinearColor InterceptColor(0.45f, 0.45f, 0.45f);
		Batcher->DrawCircle(Ground, FVector::ForwardVector, FVector::RightVector,
			InterceptColor, MaterializeDistance, 48, SDPG_World, WaveDebugBatchId);

		// 3) LA TRAJECTOIRE : d'où elle vient, où elle va. Un trait fin, pour ne pas concurrencer
		//    le mât — c'est un contexte, pas l'information principale.
		const FVector TargetGround = ProjectToGround(Wave->TargetLocation);
		Batcher->DrawLine(Ground + FVector(0.f, 0.f, DebugMastHeight * 0.5f),
			TargetGround + FVector(0.f, 0.f, DebugMastHeight * 0.5f),
			Color, SDPG_World, DebugThickness * 0.25f, Life, WaveDebugBatchId);

		// 4) LA CIBLE ET SON RAYON D'ARRIVÉE — LE seuil qui compte. C'est ici que la vague se
		//    matérialise dans le cas normal : elle s'écrase au centre du chunk le plus chargé. Le
		//    cercle est petit exprès (« j'y suis », pas « j'en suis à 150 m ») ; s'il paraît minuscule
		//    à côté du gris, c'est justement le rapport correct entre les deux notions.
		Batcher->DrawLine(TargetGround, TargetGround + FVector(0.f, 0.f, DebugMastHeight * 0.5f),
			FLinearColor::Green, SDPG_World, DebugThickness * 0.5f, Life, WaveDebugBatchId);
		Batcher->DrawCircle(TargetGround, FVector::ForwardVector, FVector::RightVector,
			FLinearColor::Green, ArrivalRadius, 32, SDPG_World, WaveDebugBatchId);

		// Le cercle d'APPROCHE FINALE, en orange : c'est lui que le mât doit toucher pour que les
		// créatures naissent. Le distinguer du rayon d'arrivée (vert) évite de confondre « là où
		// elles apparaissent » et « là où elles vont ».
		Batcher->DrawCircle(TargetGround, FVector::ForwardVector, FVector::RightVector,
			FLinearColor(1.f, 0.55f, 0.f), MaterializeStandoff, 48, SDPG_World, WaveDebugBatchId);

		// Le contour du chunk visé (100 m de côté) : c'est l'unité réelle du ciblage, et la voir
		// évite de croire que la vague vise un point alors qu'elle vise une CELLULE.
		const FVector CellCenter = FHP_ThreatGrid::CellCenter(Wave->TargetCell);
		const float Half = FHP_ThreatGrid::CellSizeCm * 0.5f;
		const float CellZ = ProjectToGround(FVector(CellCenter.X, CellCenter.Y, TargetGround.Z)).Z;
		const FVector C000(CellCenter.X - Half, CellCenter.Y - Half, CellZ);
		const FVector C100(CellCenter.X + Half, CellCenter.Y - Half, CellZ);
		const FVector C110(CellCenter.X + Half, CellCenter.Y + Half, CellZ);
		const FVector C010(CellCenter.X - Half, CellCenter.Y + Half, CellZ);
		const FLinearColor CellColor(0.f, 0.8f, 0.4f);
		Batcher->DrawLine(C000, C100, CellColor, SDPG_World, DebugThickness * 0.3f, Life, WaveDebugBatchId);
		Batcher->DrawLine(C100, C110, CellColor, SDPG_World, DebugThickness * 0.3f, Life, WaveDebugBatchId);
		Batcher->DrawLine(C110, C010, CellColor, SDPG_World, DebugThickness * 0.3f, Life, WaveDebugBatchId);
		Batcher->DrawLine(C010, C000, CellColor, SDPG_World, DebugThickness * 0.3f, Life, WaveDebugBatchId);
	}
}

TArray<FString> AHP_WaveSubsystem::GetDiagnostics() const
{
	// UNE COMMANDE QUI TESTE TOUTE LA CHAÎNE, dans l'ordre où elle peut casser. Une vague qui
	// « arrive et ne spawne rien » peut échouer à cinq endroits différents, tous silencieux et tous
	// d'apparence identique en jeu. Les distinguer par essais successifs coûte un rebuild chacun.
	TArray<FString> Lines;

	// 1) Le subsystem se voit-il lui-même, et a-t-il l'autorité ?
	Lines.Add(FString::Printf(TEXT("autorite : %s | vagues actives : %d / %d"),
		HasAuthority() ? TEXT("oui") : TEXT("NON (rien ne tournera)"),
		ActiveWaves.Num(), MaxActiveWaves));

	// 2) Voit-il des joueurs ? Sans ça, AUCUNE vague ne se matérialisera jamais.
	TArray<FVector> PlayerLocations;
	const int32 PlayerCount = GetPlayerLocations(PlayerLocations);
	if (PlayerCount == 0)
	{
		Lines.Add(TEXT("joueurs vus : 0  <-- CAUSE : sans joueur localise, rien ne se materialise"));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("joueurs vus : %d (1er en %.0f, %.0f, %.0f) | distance de materialisation %.0f m"),
			PlayerCount, PlayerLocations[0].X, PlayerLocations[0].Y, PlayerLocations[0].Z,
			MaterializeDistance / 100.f));
	}

	// 3) Le siège existe-t-il, et a-t-il de la place ?
	const AHP_SiegeSubsystem* Siege = AHP_SiegeSubsystem::Get(this);
	if (!Siege)
	{
		Lines.Add(TEXT("siege : INTROUVABLE  <-- CAUSE : la materialisation delegue au siege"));
	}
	else
	{
		Lines.Add(FString::Printf(TEXT("siege : ok | classe de creature %s | en attente de spawn %d"),
			Siege->CreatureClass ? TEXT("ok") : TEXT("ABSENTE <-- CAUSE"),
			Siege->GetPendingSpawnCount()));
	}

	// 4) Chaque vague : où elle en est, et ce qui la bloque.
	if (ActiveWaves.Num() == 0)
	{
		Lines.Add(TEXT("aucune vague active — lance /wave spawn 6 300"));
	}
	for (const AHP_Wave* Wave : ActiveWaves)
	{
		if (!IsValid(Wave))
		{
			continue;
		}

		const float DistanceToPlayer = (PlayerCount > 0)
			? FVector::Dist(Wave->GetActorLocation(), PlayerLocations[0]) : -1.f;

		int32 Candidates = 0;
		FindAbstractTarget(Wave->TargetCell, Candidates);

		Lines.Add(FString::Printf(
			TEXT("  vague %s | %d creatures | a %.0f m du joueur | reste %.0f m | cellule (%d,%d) %d cibles | refus %d"),
			*Wave->GetStateLabel(), Wave->Count,
			DistanceToPlayer / 100.f, Wave->GetRemainingDistance() / 100.f,
			Wave->TargetCell.X, Wave->TargetCell.Y, Candidates,
			Wave->FailedMaterializations));
	}

	return Lines;
}

void AHP_WaveSubsystem::RefreshHudCache()
{
	WaveHudCache.Reset();

	if (ActiveWaves.Num() == 0)
	{
		WaveHudCache.Add(TEXT("vagues 0"));
		return;
	}

	WaveHudCache.Add(FString::Printf(TEXT("vagues %d"), ActiveWaves.Num()));

	// La direction est donnée DEPUIS LE JOUEUR et non depuis le nid : c'est lui qui doit savoir où
	// regarder. Depuis le nid, l'information serait exacte et inutilisable.
	FVector ViewLocation = FVector::ZeroVector;
	bool bHasView = false;
	if (const UWorld* World = GetWorld())
	{
		for (auto It = World->GetPlayerControllerIterator(); It; ++It)
		{
			const APlayerController* PC = It->Get();
			if (const APawn* Pawn = PC ? PC->GetPawn() : nullptr)
			{
				ViewLocation = Pawn->GetActorLocation();
				bHasView = true;
				break;
			}
		}
	}

	for (const AHP_Wave* Wave : ActiveWaves)
	{
		if (!IsValid(Wave))
		{
			continue;
		}

		const FString Direction = bHasView
			? CompassDirection(ViewLocation, Wave->GetActorLocation())
			: CompassDirection(Wave->OriginLocation, Wave->TargetLocation);

		WaveHudCache.Add(FString::Printf(
			TEXT("  ! resistance planetaire — %s, %d creatures (%s)"),
			*Direction, Wave->Count, *Wave->GetStateLabel()));
	}
}

// --- Sauvegarde --------------------------------------------------------------

void AHP_WaveSubsystem::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	SavedWaves.Reset(ActiveWaves.Num());

	for (const AHP_Wave* Wave : ActiveWaves)
	{
		if (!IsValid(Wave) || Wave->State == EHP_WaveState::Finished)
		{
			continue;
		}

		// UNE VAGUE MATÉRIALISÉE NE SE SAUVEGARDE PAS. Ses créatures, elles, sont déjà prises en
		// charge par `AHP_SiegeSubsystem` (qui les photographie et leur re-attache un composant au
		// chargement). La resauvegarder ici ferait repartir un second assaut fantôme, en double de
		// créatures qui existent déjà.
		if (Wave->State == EHP_WaveState::Materialized)
		{
			continue;
		}

		FHP_WaveSaveData Data;
		Data.NestKey = Wave->NestKey;
		Data.OriginLocation = Wave->OriginLocation;
		Data.CurrentLocation = Wave->GetActorLocation();
		Data.TargetCell = Wave->TargetCell;
		Data.TargetLocation = Wave->TargetLocation;
		Data.Count = Wave->Count;
		Data.InitialCount = Wave->InitialCount;
		Data.Strength = Wave->Strength;
		Data.State = Wave->State;
		SavedWaves.Add(Data);
	}
}

void AHP_WaveSubsystem::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	ActiveWaves.Reset();

	for (const FHP_WaveSaveData& Data : SavedWaves)
	{
		// L'ACTEUR EST RECRÉÉ, PAS RESTAURÉ. Il n'a jamais été dans la sauvegarde : c'est un acteur
		// que le mod a spawné au runtime, le jeu n'en sait rien. Ce qui traverse le save, ce sont
		// ces quelques nombres — et `CurrentLocation` est celui qui compte, sans quoi une vague
		// repartirait de son nid à chaque rechargement.
		FActorSpawnParameters SpawnParams;
		SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AHP_Wave* Wave = World->SpawnActor<AHP_Wave>(
			AHP_Wave::StaticClass(), Data.CurrentLocation, FRotator::ZeroRotator, SpawnParams);
		if (!Wave)
		{
			continue;
		}

		Wave->NestKey = Data.NestKey;
		Wave->OriginLocation = Data.OriginLocation;
		Wave->TargetCell = Data.TargetCell;
		Wave->TargetLocation = Data.TargetLocation;
		Wave->Count = Data.Count;
		Wave->InitialCount = Data.InitialCount;
		Wave->Strength = Data.Strength;
		Wave->StartTime = World->GetTimeSeconds();
		Wave->State = Data.State;

		ActiveWaves.Add(Wave);
	}

	RefreshHudCache();
}
