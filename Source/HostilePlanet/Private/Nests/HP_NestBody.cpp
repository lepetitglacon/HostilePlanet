#include "Nests/HP_NestBody.h"

#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/DamageEvents.h" // FDamageEvent complet — deplace hors d'EngineTypes.h en UE5
#include "Engine/StaticMesh.h"
#include "UObject/ConstructorHelpers.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPNestBody, Log, All);

AHP_NestBody::AHP_NestBody()
{
	PrimaryActorTick.bCanEverTick = false;

	MeshComponent = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Mesh"));
	RootComponent = MeshComponent;

	// ⚠️ `ConstructorHelpers` UNIQUEMENT ici, et chemin VÉRIFIÉ sur le disque : un chemin raté est
	// fatal au chargement. Le monticule fermé de l'éclosoir à crabes — le jeu a déjà l'asset
	// parfait pour « chose organique hostile à détruire ».
	static ConstructorHelpers::FObjectFinder<UStaticMesh> BodyMesh(
		TEXT("/Game/FactoryGame/Character/Creature/Enemy/CrabHatcher/Mesh/SM_CrabHatcher_closed_01.SM_CrabHatcher_closed_01"));
	if (BodyMesh.Succeeded())
	{
		MeshComponent->SetStaticMesh(BodyMesh.Object);
	}

	// Bloquer tout : c'est ce qui rend le corps FRAPPABLE — les armes du joueur (trace, mêlée,
	// projectiles) doivent le toucher comme un obstacle du monde.
	MeshComponent->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
	MeshComponent->SetCollisionResponseToAllChannels(ECR_Block);

	Health = MaxHealth;
}

void AHP_NestBody::SetOwningNest(UHP_NestComponent* Nest)
{
	OwningNest = Nest;

	// Les PV suivent la PHASE (mesure Zapper : 5/coup — phase 1 = 50 PV = 10 coups). Lus à la
	// pose : un nid déjà debout ne durcit pas rétroactivement, le suivant si.
	if (const AHP_NestDirector* Director = AHP_NestDirector::Get(this))
	{
		MaxHealth = Director->GetNestBodyHealth();
	}
	Health = MaxHealth;
}

float AHP_NestBody::TakeDamage(float DamageAmount, const FDamageEvent& DamageEvent,
	AController* EventInstigator, AActor* DamageCauser)
{
	const float Applied = Super::TakeDamage(DamageAmount, DamageEvent, EventInstigator, DamageCauser);

	if (bDying || DamageAmount <= 0.f)
	{
		return Applied;
	}

	Health -= DamageAmount;

	// LA MESURE EST ICI : ce log est le seul moyen honnête de connaître les dégâts réels d'une
	// arme du joueur (Zapper compris) — les valeurs vivent dans les Blueprints du jeu.
	UE_LOG(LogHPNestBody, Log, TEXT("[HP] Nid touche : %.1f degats (%s, par %s) — %.0f/%.0f PV restants."),
		DamageAmount,
		DamageEvent.DamageTypeClass ? *DamageEvent.DamageTypeClass->GetName() : TEXT("type inconnu"),
		DamageCauser ? *DamageCauser->GetName() : TEXT("?"),
		FMath::Max(Health, 0.f), MaxHealth);

	if (Health <= 0.f)
	{
		bDying = true;

		// Le MÊME chemin que le cheat : soulagement, rancune, plus jamais re-promu. Le director
		// détruit le composant, dont l'EndPlay détruira ce corps — pas de double destruction, le
		// verrou bDying absorbe les derniers coups en vol.
		if (UHP_NestComponent* Nest = OwningNest.Get())
		{
			if (AHP_NestDirector* Director = AHP_NestDirector::Get(this))
			{
				UE_LOG(LogHPNestBody, Log, TEXT("[HP] Nid DETRUIT a l'arme (par %s)."),
					DamageCauser ? *DamageCauser->GetName() : TEXT("?"));
				Director->DestroyNest(Nest);
				return Applied;
			}
		}

		// Sans nid ni director (fin de monde, cellule en vol) : le corps disparaît seul.
		Destroy();
	}

	return Applied;
}
