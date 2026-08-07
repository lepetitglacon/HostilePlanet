#include "Nests/HP_NestComponent.h"

#include "Nests/HP_NestBody.h"
#include "Nests/HP_NestDirector.h"
#include "Threat/HP_ThreatSubsystem.h"
#include "Waves/HP_WaveSubsystem.h"

#include "Creature/FGCreature.h"
#include "Creature/FGCreatureSpawner.h"
#include "Creature/Enemy/FGEnemy.h"
#include "Engine/World.h"

TArray<TWeakObjectPtr<UHP_NestComponent>> UHP_NestComponent::ActiveNests;
bool UHP_NestComponent::bAccumulationEnabled = true;
bool UHP_NestComponent::bNestBodiesEnabled = true;

UHP_NestComponent::UHP_NestComponent()
{
	// Aucun tick : l'accumulation est pilotée par le tourniquet du director.
	PrimaryComponentTick.bCanEverTick = false;
}

UHP_NestComponent* UHP_NestComponent::FindOrAdd(AActor* Owner)
{
	if (!IsValid(Owner))
	{
		return nullptr;
	}

	if (UHP_NestComponent* Existing = Owner->FindComponentByClass<UHP_NestComponent>())
	{
		return Existing;
	}

	UHP_NestComponent* Nest = NewObject<UHP_NestComponent>(Owner);
	Nest->RegisterComponent();
	return Nest;
}

const TArray<TWeakObjectPtr<UHP_NestComponent>>& UHP_NestComponent::GetAll()
{
	return ActiveNests;
}

UHP_NestComponent* UHP_NestComponent::FindNearest(const FVector& Location)
{
	UHP_NestComponent* Best = nullptr;
	float BestDistSq = TNumericLimits<float>::Max();

	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : ActiveNests)
	{
		UHP_NestComponent* Nest = Weak.Get();
		if (!IsValid(Nest))
		{
			continue;
		}

		const float DistSq = FVector::DistSquared(Location, Nest->GetNestLocation());
		if (DistSq < BestDistSq)
		{
			BestDistSq = DistSq;
			Best = Nest;
		}
	}

	return Best;
}

bool UHP_NestComponent::IsHostileCreatureClass(const TSubclassOf<AFGCreature>& CreatureClass)
{
	if (!CreatureClass)
	{
		return false;
	}

	// DEUX criteres, en OU — et c'est important : le jeu marque l'hostilite de DEUX facons
	// independantes, et exiger les deux ne promeut rien du tout (bug vecu).
	//
	// docs/Mob_Hierarchy_Guide.md, §2 : « les creatures concretes du jeu (Hog, Spitter,
	// Stinger...) sont des Blueprints qui heritent de AFGCreature OU AFGEnemy ». Deriver
	// d'AFGEnemy est un marqueur d'hostilite, mais un Blueprint peut tres bien deriver
	// directement d'AFGCreature en posant mIsPassiveCreature = false.
	if (CreatureClass->IsChildOf(AFGEnemy::StaticClass()))
	{
		return true;
	}

	const AFGCreature* DefaultCreature = CreatureClass->GetDefaultObject<AFGCreature>();
	return DefaultCreature && !DefaultCreature->IsPassiveCreature();
}

FString UHP_NestComponent::FactionToString(EHP_NestFaction InFaction)
{
	switch (InFaction)
	{
	case EHP_NestFaction::Forest: return TEXT("foret");
	case EHP_NestFaction::Desert: return TEXT("desert");
	case EHP_NestFaction::Cave:   return TEXT("grottes");
	case EHP_NestFaction::Swamp:  return TEXT("marais");
	default:                      return TEXT("neutre");
	}
}

void UHP_NestComponent::BeginPlay()
{
	Super::BeginPlay();

	ActiveNests.Add(this);
	ActiveNests.RemoveAll([](const TWeakObjectPtr<UHP_NestComponent>& Weak) { return !Weak.IsValid(); });

	// Si le porteur EST un spawner, il fournit les créatures : c'est le cas des nids promus
	// depuis la carte. Un nid buildable, lui, appellera SetLinkedSpawner avec le sien.
	if (AFGCreatureSpawner* OwnerSpawner = Cast<AFGCreatureSpawner>(GetOwner()))
	{
		LinkedSpawner = OwnerSpawner;
		bFromWorldSpawner = true;
	}

	// Le nid reprend l'etat que le director a garde pour lui (#38). Ce composant est peut-etre le
	// dixieme a occuper cet endroit depuis le debut de la partie : le world partition l'a cree et
	// detruit a chaque aller-retour du joueur. Sa jauge n'est pas a lui, elle est au LIEU.
	if (AHP_NestDirector* Director = AHP_NestDirector::Get(this))
	{
		Director->RestoreNestState(this);
	}
}

void UHP_NestComponent::SetLinkedSpawner(AFGCreatureSpawner* Spawner)
{
	LinkedSpawner = Spawner;
}

AFGCreatureSpawner* UHP_NestComponent::GetLinkedSpawner() const
{
	return LinkedSpawner.Get();
}

void UHP_NestComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	// On rend l'etat AVANT de quitter le registre. C'est le seul moment ou l'on sait encore ce que
	// ce nid avait accumule — apres, le composant est detruit avec sa cellule et la jauge est
	// perdue. Vrai a chaque deplacement du joueur, pas seulement a la fermeture du jeu.
	if (AHP_NestDirector* Director = AHP_NestDirector::Get(this))
	{
		Director->RememberNestState(this);
	}

	ActiveNests.RemoveAll([this](const TWeakObjectPtr<UHP_NestComponent>& Weak)
	{
		return !Weak.IsValid() || Weak.Get() == this;
	});

	// Le corps suit la cellule de son nid : le laisser derriere donnerait des monticules
	// frappables dont le nid n'existe plus.
	DestroyBody();

	Super::EndPlay(EndPlayReason);
}

void UHP_NestComponent::EnsureBody()
{
	if (!bNestBodiesEnabled || Body.IsValid() || !bFromWorldSpawner)
	{
		return; // les nids POSES par le joueur ont deja un batiment pour corps
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return;
	}

	// Orientation aleatoire : cinquante monticules alignes plein nord se liraient comme un copier-
	// coller. Spawn NU (PersistentLevel) : c'est l'EndPlay du composant qui gere sa duree de vie.
	const FTransform BodyTransform(
		FRotator(0.f, FMath::FRandRange(0.f, 360.f), 0.f), GetNestLocation());
	AHP_NestBody* NewBody = World->SpawnActor<AHP_NestBody>(AHP_NestBody::StaticClass(), BodyTransform);
	if (NewBody)
	{
		NewBody->SetOwningNest(this);
		Body = NewBody;
	}
}

void UHP_NestComponent::DestroyBody()
{
	if (AHP_NestBody* ExistingBody = Body.Get())
	{
		ExistingBody->Destroy();
	}
	Body = nullptr;
}

FVector UHP_NestComponent::GetNestLocation() const
{
	const AActor* Owner = GetOwner();
	return Owner ? Owner->GetActorLocation() : FVector::ZeroVector;
}

float UHP_NestComponent::SetStrength(float NewStrength)
{
	Strength = FMath::Clamp(NewStrength, 0.f, MaxStrength);
	return Strength;
}

float UHP_NestComponent::AddStrength(float Delta)
{
	return SetStrength(Strength + Delta);
}

bool UHP_NestComponent::IsInTerritory(const FVector& Location) const
{
	// Distance 2D : un territoire est une zone de la CARTE, pas une sphère. Un joueur 200 m plus
	// haut sur une plateforme est toujours chez le nid — même logique que les colonnes de la grille.
	return FVector::DistSquared2D(Location, GetNestLocation()) <= FMath::Square(TerritoryRadius);
}

void UHP_NestComponent::AccumulateStrength(float DeltaSeconds)
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return;
	}

	// La menace RESSENTIE au nid : socle global + pression locale lissée (#19). C'est cette
	// méthode et pas GetThreat() — sinon tous les nids de la carte se chargeraient à la même
	// vitesse et la géographie ne voudrait plus rien dire.
	LastThreatSample = 0.f;
	if (const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this))
	{
		LastThreatSample = Threat->GetThreatAtLocation(GetNestLocation());
	}

	LastGainPerSecond = StrengthPerSecond + StrengthPerThreatPerSecond * LastThreatSample;

	// LES DEUX FACES DE LA DESTRUCTION (#37), et elles ne parlent pas de la même chose.
	//
	// Le SOULAGEMENT est local : autour d'un nid mort, la vie reprend lentement. C'est ce qui rend
	// un secteur nettoyé habitable, sinon détruire n'aurait aucune récompense.
	//
	// La RANCUNE est celle de la faction, sans géographie : chaque nid perdu fait monter les nids
	// RESTANTS du même biome. C'est ce qui interdit de grignoter — un marais entamé et laissé en
	// l'état devient plus dangereux qu'un marais intact.
	//
	// Les deux s'appliquent au gain AFFICHÉ et pas seulement à la jauge : le HUD doit montrer un
	// nid qui s'emballe ou qui s'endort, sinon le joueur ne fait pas le lien avec ce qu'il a fait.
	if (const AHP_NestDirector* Director = AHP_NestDirector::Get(this))
	{
		LastGainPerSecond *= Director->GetReliefMultiplierAt(GetNestLocation());
		LastGainPerSecond *= Director->GetGrievanceMultiplier(Faction);
	}

	// Le gain reste calculé quand l'accumulation est coupée : le HUD montre ce que le nid
	// GAGNERAIT, ce qui permet de régler les coefficients jauge figée.
	if (!bAccumulationEnabled)
	{
		return;
	}

	AddStrength(LastGainPerSecond * DeltaSeconds);
}

bool UHP_NestComponent::ChooseTargetCell(FIntPoint& OutCell, FVector& OutLocation, float& OutScore) const
{
	const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	if (!Threat)
	{
		return false;
	}

	const FVector NestLocation = GetNestLocation();
	const float RangeSq = FMath::Square(FMath::Max(AttackRange, 1.f));

	bool bFound = false;
	FIntPoint BestKey = FIntPoint::ZeroValue;
	float BestScore = 0.f;

	for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Threat->GetGrid().GetCells())
	{
		if (Pair.Value.IsEmpty() || Pair.Value.Footprint <= 0.f)
		{
			continue;
		}

		const FVector CellCenter = FHP_ThreatGrid::CellCenter(Pair.Key);
		const float DistSq = FVector::DistSquared2D(CellCenter, NestLocation);
		if (DistSq > RangeSq)
		{
			continue;
		}

		// Empreinte divisée par la distance. Ni « la plus proche » (le nid taperait le premier
		// bout de convoyeur venu) ni « la plus grosse » (il traverserait la carte pour la
		// raffinerie principale). Le compromis rend l'attaque lisible : ça vient d'à côté, et ça
		// vise ce qui compte à côté.
		const float DistanceInCells = FMath::Sqrt(DistSq) / FHP_ThreatGrid::CellSizeCm;
		const float Score = Pair.Value.Footprint / (1.f + DistanceInCells);

		if (Score > BestScore)
		{
			BestScore = Score;
			BestKey = Pair.Key;
			bFound = true;
		}
	}

	if (!bFound)
	{
		return false;
	}

	OutCell = BestKey;
	OutScore = BestScore;

	// Z de la cible : celui du nid. La grille est XY — elle ne sait pas à quelle altitude est
	// l'usine, et les créatures marchent au sol de toute façon.
	OutLocation = FHP_ThreatGrid::CellCenter(BestKey);
	OutLocation.Z = NestLocation.Z;
	return true;
}

int32 UHP_NestComponent::TryLaunchAssault(bool bForce)
{
	const AActor* Owner = GetOwner();
	if (!Owner || !Owner->HasAuthority())
	{
		return 0;
	}

	if (!bForce && Strength < AttackThreshold)
	{
		return 0;
	}

	FIntPoint TargetCell;
	FVector TargetLocation;
	float TargetScore = 0.f;
	if (!ChooseTargetCell(TargetCell, TargetLocation, TargetScore))
	{
		// Rien à attaquer à portée : le nid GARDE sa force. Elle attend que le joueur s'installe
		// dans le coin — c'est ce qui fait qu'une usine posée près d'un vieux nid déjà chargé se
		// prend une attaque presque tout de suite.
		return 0;
	}

	// UN NID N'ENVOIE PLUS DES CRÉATURES, IL ENVOIE UNE VAGUE (#50). C'est le même assaut, mais qui
	// commence par un voyage : les créatures n'apparaissent qu'à l'arrivée, et seulement si
	// quelqu'un est là pour les voir. Avant ce changement, un nid situé à 3 km du joueur faisait
	// naître six créatures que le world partition effaçait aussitôt — l'attaque était décidée,
	// payée, et n'avait jamais lieu.
	AHP_WaveSubsystem* Waves = AHP_WaveSubsystem::Get(this);
	if (!Waves)
	{
		return 0;
	}

	const int32 Wanted = FMath::Clamp(
		FMath::FloorToInt(Strength / FMath::Max(StrengthPerCreature, 0.01f)),
		1, FMath::Max(1, MaxCreaturesPerAssault));

	const AHP_Wave* Wave = Waves->LaunchWave(this, TargetLocation, Wanted);
	if (!Wave)
	{
		// Plafond de vagues atteint : on ne dépense RIEN. Sinon un nid se viderait à répétition sans
		// rien envoyer, et la carte finirait avec des nids à zéro et aucune attaque — un système qui
		// a l'air cassé alors qu'il se protège.
		return 0;
	}

	// L'effectif ENGAGÉ, pas l'effectif spawné : la vague le porte jusqu'à sa matérialisation. Le
	// nid paie l'assaut qu'il a décidé, comme avant.
	const int32 Sent = Wanted;

	AddStrength(-Sent * StrengthPerCreature);
	LastTargetCell = TargetCell;
	++AssaultCount;

	return Sent;
}

float UHP_NestComponent::GetBestTargetScore() const
{
	FIntPoint Cell;
	FVector Location;
	float Score = 0.f;
	return ChooseTargetCell(Cell, Location, Score) ? Score : 0.f;
}

int32 UHP_NestComponent::GetAliveCreatureCount() const
{
	// On demande au spawner plutôt que de tenir notre propre compte : c'est lui qui gère déjà
	// spawn, despawn par distance et respawn. Deux comptages finiraient par diverger.
	const AFGCreatureSpawner* Spawner = LinkedSpawner.Get();
	if (!IsValid(Spawner))
	{
		return 0;
	}

	int32 Alive = 0;
	for (const AFGCreature* Creature : Spawner->GetCreatures())
	{
		if (IsValid(Creature))
		{
			++Alive;
		}
	}
	return Alive;
}
