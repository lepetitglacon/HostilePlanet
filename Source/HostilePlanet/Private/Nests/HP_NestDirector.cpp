#include "Nests/HP_NestDirector.h"

#include "Nests/HP_NestComponent.h"
#include "Debug/HP_DebugHud.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Nests/HP_CreatureSpawner.h"
#include "Creature/FGCreatureSpawner.h"
#include "FGCreatureSubsystem.h"
#include "FGAtmosphereVolume.h"
#include "Atmosphere/UFGBiome.h"
#include "FGGamePhaseManager.h"
#include "FGGamePhase.h"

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

				// Le gate de phase etait INVISIBLE : « pourquoi rien n'attaque ? » n'avait aucune
				// reponse a l'ecran. Une ligne quand il bloque, rien quand il ne bloque pas.
				if (const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
				{
					const int32 Phase = GetGamePhaseIndex();
					if (Phase >= 0 && Phase < Fauna->MinGamePhaseForAssaults)
					{
						NestHudCache.Add(FString::Printf(TEXT("attaques auto BLOQUEES : phase %d requise (actuelle %d)"),
							Fauna->MinGamePhaseForAssaults + 1, Phase + 1));
					}
				}
			}

			NestHudCache.Add(FString::Printf(TEXT("nids %d charges  (dont %d promus, %d renforces)  |  %d en memoire"),
				UHP_NestComponent::GetAll().Num(), PromotedCount, ReinforcedCount, GetRememberedNestCount()));

			// Le soulagement ne se voit nulle part ailleurs : un nid qui n'accumule plus ressemble
			// a un nid casse. Cette ligne est la difference entre « ca marche » et « c'est buggue ».
			if (Reliefs.Num() > 0)
			{
				const APawn* ReliefPawn = World ? UGameplayStatics::GetPlayerPawn(World, 0) : nullptr;
				const float Here = ReliefPawn ? GetReliefMultiplierAt(ReliefPawn->GetActorLocation()) : 1.f;
				NestHudCache.Add(FString::Printf(TEXT("soulagement %d zone(s)  |  ici accumulation x%.2f"),
					Reliefs.Num(), Here));
			}

			// La rancune est INVISIBLE sur le terrain : rien ne distingue a l'oeil un nid qui monte
			// deux fois plus vite. Sans cette ligne, l'escalade passerait pour un dereglement.
			for (const FHP_FactionGrievance& Grievance : Grievances)
			{
				if (Grievance.NestsLost > 0)
				{
					NestHudCache.Add(FString::Printf(TEXT("rancune %-7s %d nid(s) perdu(s) -> x%.2f"),
						*UHP_NestComponent::FactionToString(Grievance.Faction),
						Grievance.NestsLost, GetGrievanceMultiplier(Grievance.Faction)));
				}
			}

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

FName AHP_NestDirector::MakeNestKey(const AActor* Owner)
{
	return IsValid(Owner) ? FName(*Owner->GetPathName()) : NAME_None;
}

void AHP_NestDirector::RestoreNestState(UHP_NestComponent* Nest)
{
	if (!IsValid(Nest))
	{
		return;
	}

	const FName Key = MakeNestKey(Nest->GetOwner());
	const FHP_NestSaveData* State = NestStates.Find(Key);
	if (!State)
	{
		return; // premier passage sur ce nid : ses valeurs par defaut font l'affaire
	}

	Nest->SetStrength(State->Strength);
	Nest->Faction = State->Faction;
	Nest->AssaultCount = State->AssaultCount;
}

void AHP_NestDirector::RememberNestState(const UHP_NestComponent* Nest)
{
	if (!IsValid(Nest))
	{
		return;
	}

	const FName Key = MakeNestKey(Nest->GetOwner());
	if (Key.IsNone())
	{
		return;
	}

	// FindOrAdd et non Add : un nid deja marque detruit ne doit pas ressusciter parce que son
	// composant a vecu quelques secondes de plus que l'ordre de destruction.
	FHP_NestSaveData& State = NestStates.FindOrAdd(Key);
	State.NestKey = Key;
	State.Strength = Nest->GetStrength();
	State.Faction = Nest->Faction;
	State.AssaultCount = Nest->AssaultCount;
}

bool AHP_NestDirector::IsNestDestroyed(FName NestKey) const
{
	const FHP_NestSaveData* State = NestStates.Find(NestKey);
	return State && State->bDestroyed;
}

void AHP_NestDirector::DestroyNest(UHP_NestComponent* Nest)
{
	if (!IsValid(Nest))
	{
		return;
	}

	const FName Key = MakeNestKey(Nest->GetOwner());
	const FVector Location = Nest->GetNestLocation();
	const float TerritoryRadius = Nest->TerritoryRadius;

	// 1. On note l'endroit comme mort AVANT de retirer le composant : son EndPlay va appeler
	//    RememberNestState, qui fait un FindOrAdd — l'entree doit deja porter bDestroyed, sinon la
	//    promotion suivante rendrait le nid a la vie avec la force qu'il avait a sa mort.
	FHP_NestSaveData& State = NestStates.FindOrAdd(Key);
	State.NestKey = Key;
	State.bDestroyed = true;
	State.Strength = 0.f;

	// 2. La faction retient le coup (#37, envers du soulagement). C'est ici, dans la destruction,
	//    que se decide l'escalade : les nids RESTANTS du meme biome monteront plus vite. Detruire
	//    un nid n'est donc pas un grignotage gratuit — c'est le debut d'un travail a finir.
	SetNestsLost(Nest->Faction, GetNestsLost(Nest->Faction) + 1);

	// 3. Le soulagement regional. Son rayon depasse le territoire du nid mort : ses voisins
	//    immediats faisaient partie du meme ensemble, et c'est la region entiere qui doit se
	//    ressentir de la perte — sinon detruire un nid parmi cinq ne se remarque pas.
	if (ReliefDuration > 0.f && TerritoryRadius > 0.f)
	{
		FHP_NestRelief Relief;
		Relief.Location = Location;
		Relief.Radius = TerritoryRadius * FMath::Max(ReliefRadiusScale, 0.f);
		Relief.Duration = ReliefDuration;
		Relief.Remaining = ReliefDuration;
		Relief.Strength = FMath::Clamp(ReliefStrength, 0.f, 1.f);
		Reliefs.Add(Relief);
	}

	// 4. Retour immediat : les creatures du nid disparaissent. Le spawner vanilla, lui, reste et
	//    refera de la faune plus tard — c'est voulu. Ce que le joueur vient de tuer, c'est
	//    l'organisation d'un lieu, pas les animaux de la region.
	if (AFGCreatureSpawner* Spawner = Nest->GetLinkedSpawner())
	{
		Spawner->DestroyCreatures();
	}

	// 5. L'acteur cesse d'etre un nid.
	Nest->DestroyComponent();

	// Un nid POSE par le joueur (buildable) n'a rien a faire de plus : le demantelement du
	// batiment suit son propre chemin. On ne detruit donc pas l'acteur ici.
}

int32 AHP_NestDirector::GetNestsLost(EHP_NestFaction Faction) const
{
	for (const FHP_FactionGrievance& Grievance : Grievances)
	{
		if (Grievance.Faction == Faction)
		{
			return Grievance.NestsLost;
		}
	}
	return 0;
}

void AHP_NestDirector::SetNestsLost(EHP_NestFaction Faction, int32 Count)
{
	for (FHP_FactionGrievance& Grievance : Grievances)
	{
		if (Grievance.Faction == Faction)
		{
			Grievance.NestsLost = FMath::Max(0, Count);
			return;
		}
	}

	FHP_FactionGrievance New;
	New.Faction = Faction;
	New.NestsLost = FMath::Max(0, Count);
	Grievances.Add(New);
}

float AHP_NestDirector::GetGrievanceMultiplier(EHP_NestFaction Faction) const
{
	const int32 Lost = GetNestsLost(Faction);
	if (Lost <= 0)
	{
		return 1.f;
	}

	// Lineaire et plafonnee. Une progression geometrique donnerait, au dixieme nid detruit, des
	// jauges qui se remplissent en quelques secondes — le joueur ne verrait plus la difference
	// entre « la faction se rebelle » et « le mod est casse ».
	return 1.f + FMath::Min(GrievancePerNestLost * Lost, FMath::Max(MaxGrievance, 0.f));
}

float AHP_NestDirector::GetReliefMultiplierAt(const FVector& Location) const
{
	// LE PLUS FORT, et pas la somme : trois nids detruits cote a cote donneraient une somme
	// superieure a 1, donc un arret total la ou l'on n'a fait qu'un peu mieux qu'une destruction
	// seule. Le maximum garde un effet lisible et borne.
	float Worst = 0.f;

	for (const FHP_NestRelief& Relief : Reliefs)
	{
		if (Relief.Duration <= 0.f || Relief.Remaining <= 0.f)
		{
			continue;
		}

		// Distance 2D, comme les territoires : un soulagement couvre une zone de la CARTE.
		if (FVector::DistSquared2D(Location, Relief.Location) > FMath::Square(Relief.Radius))
		{
			continue;
		}

		// Resorption lineaire : plein effet a la destruction, plus rien a l'echeance.
		const float Current = Relief.Strength * (Relief.Remaining / Relief.Duration);
		Worst = FMath::Max(Worst, Current);
	}

	return FMath::Clamp(1.f - Worst, 0.f, 1.f);
}

FString AHP_NestDirector::GetBiomeNameAt(const FVector& Location)
{
	UWorld* World = GetWorld();
	if (!World)
	{
		return FString();
	}

	const float Now = World->GetTimeSeconds();
	if (BiomeVolumes.Num() == 0 || (Now - BiomeVolumesTime) > BiomeVolumesRefresh)
	{
		BiomeVolumesTime = Now;
		BiomeVolumes.Reset();
		for (TActorIterator<AFGAtmosphereVolume> It(World); It; ++It)
		{
			if (IsValid(*It) && It->mBiome)
			{
				BiomeVolumes.Add(*It);
			}
		}
	}

	// Les volumes se CHEVAUCHENT (une lisiere appartient aux deux biomes voisins) et le jeu les
	// departage par priorite pour son brouillard. On fait pareil, sinon la faction d'un nid pose
	// sur une frontiere dependrait de l'ordre des acteurs dans le monde.
	AFGAtmosphereVolume* Best = nullptr;
	float BestPriority = -TNumericLimits<float>::Max();

	for (const TWeakObjectPtr<AFGAtmosphereVolume>& Weak : BiomeVolumes)
	{
		AFGAtmosphereVolume* Volume = Weak.Get();
		if (!IsValid(Volume) || !Volume->EncompassesPoint(Location))
		{
			continue;
		}
		if (Volume->GetPriority() > BestPriority)
		{
			BestPriority = Volume->GetPriority();
			Best = Volume;
		}
	}

	if (!Best || !Best->mBiome)
	{
		return FString();
	}

	// DebugName est renseigne sur la plupart des biomes, mais pas tous ; le nom de l'asset
	// (Biome_Atmosphere_Swamp) porte la meme information et ne manque jamais.
	const FName DebugName = Best->mBiome->DebugName;
	return DebugName.IsNone() ? Best->mBiome->GetName() : DebugName.ToString();
}

int32 AHP_NestDirector::GetGamePhaseIndex() const
{
	AFGGamePhaseManager* PhaseManager = AFGGamePhaseManager::Get(GetWorld());
	if (!PhaseManager)
	{
		return -1;
	}

	UFGGamePhase* Phase = PhaseManager->GetCurrentGamePhase();
	return Phase ? PhaseManager->GetGamePhaseIndexFromGamePhase(Phase) : -1;
}

FInt32Interval AHP_NestDirector::GetTargetPopulation() const
{
	if (PopulationByPhase.Num() == 0)
	{
		return FInt32Interval(1, 1);
	}

	// Phase inconnue (gestionnaire pas encore la, tres tot au chargement) : on prend la premiere
	// entree. Sous-estimer est le bon defaut — on ne veut pas d'une carte de fin de partie posee
	// sur un joueur qui vient d'atterrir parce que la lecture a echoue une fois.
	const int32 PhaseIndex = GetGamePhaseIndex();
	const int32 Clamped = FMath::Clamp(PhaseIndex, 0, PopulationByPhase.Num() - 1);
	return PopulationByPhase[Clamped];
}

float AHP_NestDirector::GetNestBodyHealth() const
{
	if (NestBodyHealthByPhase.Num() == 0)
	{
		return 50.f;
	}
	const int32 PhaseIndex = GetGamePhaseIndex();
	const int32 Clamped = FMath::Clamp(PhaseIndex, 0, NestBodyHealthByPhase.Num() - 1);
	return FMath::Max(NestBodyHealthByPhase[Clamped], 1.f);
}

bool AHP_NestDirector::ReinforceSpawner(AFGCreatureSpawner* Spawner)
{
	if (!IsValid(Spawner) || !bReinforceSpawners)
	{
		return false;
	}

	const FInt32Interval Target = GetTargetPopulation();
	const int32 WantedMin = FMath::Max(1, Target.Min);
	const int32 WantedMax = FMath::Max(WantedMin, Target.Max);

	// La propriete est PROTECTED : inaccessible en C++ depuis ici, et un spawner etant un acteur du
	// niveau, ni le sous-classement ni l'heritage ne sont sur la table. Le systeme de proprietes,
	// lui, adresse la memoire par le nom declare dans l'UPROPERTY — il ignore public/protected.
	// Resolue UNE fois : c'est la meme classe pour tous les spawners de la carte.
	static FStructProperty* NumberProperty = nullptr;
	static bool bPropertyResolved = false;
	if (!bPropertyResolved)
	{
		bPropertyResolved = true;
		NumberProperty = FindFProperty<FStructProperty>(
			AFGCreatureSpawner::StaticClass(), TEXT("mNumberOfCreatures"));
	}

	if (!NumberProperty || NumberProperty->Struct != TBaseStructure<FInt32Interval>::Get())
	{
		// Le jeu a renomme ou retype la propriete : on ne renforce plus, et on ne casse rien.
		// Le mod continue de tourner avec les populations d'origine.
		return false;
	}

	FInt32Interval* Number = NumberProperty->ContainerPtrToValuePtr<FInt32Interval>(Spawner);
	if (!Number)
	{
		return false;
	}

	// ON NE REDUIT JAMAIS. Certains spawners du jeu sont deja genereux (une meute dans une grotte) ;
	// les ramener a notre intervalle serait AFFAIBLIR la carte au nom de la durcir.
	if (Number->Min >= WantedMin && Number->Max >= WantedMax)
	{
		return false;
	}

	Number->Min = FMath::Max(Number->Min, WantedMin);
	Number->Max = FMath::Max(Number->Max, WantedMax);

	// PopulateSpawnData redimensionne la liste interne : sans cet appel, la nouvelle valeur ne
	// serait lue qu'a la prochaine initialisation du spawner, c'est-a-dire peut-etre jamais.
	Spawner->PopulateSpawnData();

	++ReinforcedCount;
	return true;
}

EHP_NestFaction AHP_NestDirector::ResolveFaction(const FVector& Location, const TSubclassOf<AFGCreature>& CreatureClass)
{
	// 1. Le biome. On teste par mot-cle sur le nom : les assets s'appellent Biome_Atmosphere_Swamp,
	//    Biome_RockyDesert_Main_01, Biome_Atmosphere_Cave_Desert... L'ORDRE DES TESTS COMPTE —
	//    « Cave_Desert » est une grotte avant d'etre un desert, donc les grottes passent en premier.
	const FString Biome = GetBiomeNameAt(Location);
	if (!Biome.IsEmpty())
	{
		if (Biome.Contains(TEXT("Cave")))                                { return EHP_NestFaction::Cave; }
		if (Biome.Contains(TEXT("Swamp")))                               { return EHP_NestFaction::Swamp; }
		if (Biome.Contains(TEXT("Desert")) || Biome.Contains(TEXT("Dune"))
			|| Biome.Contains(TEXT("Oasis")))                            { return EHP_NestFaction::Desert; }
		if (Biome.Contains(TEXT("Forest")) || Biome.Contains(TEXT("Jungle"))
			|| Biome.Contains(TEXT("Bamboo")))                           { return EHP_NestFaction::Forest; }

		// Grassfields, SpireCoast, BlueCrater... : la zone de depart et les plaines restent
		// NEUTRES, et c'est tres bien ainsi — c'est la ou le joueur commence.
		return EHP_NestFaction::Neutral;
	}

	// 2. Repli par l'espece, pour les endroits qu'aucun volume ne couvre.
	if (CreatureClass)
	{
		const FString Creature = CreatureClass->GetName();
		if (Creature.Contains(TEXT("Stinger")))                          { return EHP_NestFaction::Cave; }
		if (Creature.Contains(TEXT("Spitter")))                          { return EHP_NestFaction::Desert; }
		if (Creature.Contains(TEXT("Hog")))                              { return EHP_NestFaction::Forest; }
	}

	return EHP_NestFaction::Neutral;
}

void AHP_NestDirector::PreSaveGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	// Les nids CHARGES ont l'etat le plus recent (ils ont accumule depuis leur arrivee) ; ceux qui
	// dorment dans la map n'ont pas bouge. On rafraichit donc les premiers avant d'aplatir.
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		RememberNestState(Weak.Get());
	}

	SavedNests.Reset(NestStates.Num());
	for (const TPair<FName, FHP_NestSaveData>& Pair : NestStates)
	{
		SavedNests.Add(Pair.Value);
	}
}

void AHP_NestDirector::PostLoadGame_Implementation(int32 saveVersion, int32 gameVersion)
{
	NestStates.Reset();
	for (const FHP_NestSaveData& Data : SavedNests)
	{
		if (!Data.NestKey.IsNone())
		{
			NestStates.Add(Data.NestKey, Data);
		}
	}

	// On reapplique aux nids DEJA vivants. La promotion (2 s apres BeginPlay) passera bien apres
	// ce chargement, mais un nid buildable attache son composant dans son propre BeginPlay et
	// l'ordre relatif de deux acteurs sauvegardes n'est garanti par rien. Repasser ici coute une
	// boucle sur une poignee d'elements et supprime la question.
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		RestoreNestState(Weak.Get());
	}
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

	// LE JOUEUR VIENT DE FRANCHIR UNE PHASE : la carte se durcit derriere lui, y compris la ou il
	// est deja passe. On repasse donc sur les spawners DEJA promus, que la promotion ignore par
	// construction (elle ne voit que les nouveaux).
	//
	// Compare a un delegue sur mOnCurrentGamePhaseUpdated : ce sondage-ci tourne toutes les 5 s,
	// coute une comparaison d'entiers, et surtout il ne peut pas rater l'evenement — un delegue
	// branche apres le franchissement, ou perdu au chargement d'une sauvegarde, laisserait la
	// carte figee a l'ancienne phase sans que rien ne le signale.
	const int32 CurrentPhase = GetGamePhaseIndex();
	if (bReinforceSpawners && CurrentPhase != LastAppliedPhase)
	{
		LastAppliedPhase = CurrentPhase;

		for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
		{
			if (UHP_NestComponent* Nest = Weak.Get())
			{
				ReinforceSpawner(Nest->GetLinkedSpawner());
			}
		}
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

		// Un nid detruit par le joueur reste detruit (#37). Sans ce test, la promotion — qui
		// tourne toutes les 5 secondes — le ferait renaitre a la premiere cellule rechargee, et
		// la destruction n'aurait aucun sens.
		if (IsNestDestroyed(MakeNestKey(Spawner)))
		{
			continue;
		}

		// PAS DE SELECTION, ET C'EST UN CHOIX (#31). On aurait pu n'en garder qu'un tous les 250 m,
		// ou plafonner a vingt. Mais un nid partout, c'est ce qui rend une ZONE dangereuse plutot
		// qu'un point sur la carte : pour rendre un secteur sur, il faut le nettoyer entierement,
		// ce qui donne une raison d'explorer et fait de la destruction (#37) un travail de terrain.
		// Le cout est tenu par ailleurs — un seul tourniquet d'accumulation, un seul arbitre.
		if (UHP_NestComponent* Nest = UHP_NestComponent::FindOrAdd(Spawner))
		{
			++Promoted;

			// La population se regle A LA PROMOTION, donc une fois par spawner et par session :
			// c'est le seul moment ou l'on tient le spawner juste apres son chargement et avant
			// qu'il ait fait apparaitre quoi que ce soit.
			ReinforceSpawner(Spawner);

			// La faction est posee A LA PROMOTION et pas relue ensuite : un nid ne change pas de
			// biome. RestoreNestState (appele dans le BeginPlay du composant, donc DEJA passe ici)
			// a pu en remettre une venant de la sauvegarde — on ne l'ecrase pas.
			if (Nest->Faction == EHP_NestFaction::Neutral)
			{
				Nest->Faction = ResolveFaction(Nest->GetNestLocation(), Spawner->GetCreatureToSpawn());
			}
		}
	}

	if (Promoted > 0)
	{
		PromotedCount += Promoted;
	}

	// Les corps frappables se posent au rythme de la promotion : un nid déjà promu dont la cellule
	// vient de recharger a perdu son corps (EndPlay), ce passage le lui rend. C'est aussi ici — et
	// pas dans le BeginPlay du composant — que `bFromWorldSpawner` est déjà posé.
	if (UHP_NestComponent::bNestBodiesEnabled)
	{
		for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
		{
			if (UHP_NestComponent* Nest = Weak.Get())
			{
				Nest->EnsureBody();
			}
		}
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

	// Resorption des soulagements (#37). Ici et pas dans un timer a part : c'est le meme temps
	// qui fait monter les jauges et qui efface le calme, les deux doivent avancer ensemble.
	if (Reliefs.Num() > 0)
	{
		for (FHP_NestRelief& Relief : Reliefs)
		{
			Relief.Remaining -= Elapsed;
		}
		Reliefs.RemoveAll([](const FHP_NestRelief& Relief) { return Relief.Remaining <= 0.f; });
	}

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

	// LA PHASE OUVRE LE HARCELEMENT (#51). Avant, la carte est un decor : le joueur decouvre le
	// jeu, pose son HUB, apprend les convoyeurs — se faire attaquer a ce moment-la n'apprend rien
	// et n'a rien a defendre. La phase 2 est le moment ou il a une usine qui tourne et de quoi se
	// battre, donc le moment ou une attaque devient une PARTIE du jeu plutot qu'une punition.
	//
	// C'est ici et pas dans le nid : les nids continuent d'accumuler pendant la phase 1 (leur jauge
	// monte avec l'empreinte du joueur), ils sont simplement empeches de PARTIR. Une usine posee
	// tot pres d'un vieux nid se prend donc une premiere vague serieuse des l'ouverture — ce qui
	// est exactement l'histoire qu'on veut raconter, et que couper l'accumulation effacerait.
	//
	// `GetGamePhaseIndex()` renvoie -1 si le gestionnaire est introuvable : on ne bloque pas dans
	// ce cas, sinon une lecture qui echoue eteindrait silencieusement tout le mod.
	if (const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
	{
		const int32 Phase = GetGamePhaseIndex();
		if (Phase >= 0 && Phase < Fauna->MinGamePhaseForAssaults)
		{
			return;
		}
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
