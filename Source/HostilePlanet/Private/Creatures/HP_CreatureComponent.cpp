#include "Creatures/HP_CreatureComponent.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

UHP_CreatureComponent::UHP_CreatureComponent()
{
	// Pas besoin de Tick : on agit une seule fois, au spawn.
	PrimaryComponentTick.bCanEverTick = false;
}

void UHP_CreatureComponent::BeginPlay()
{
	Super::BeginPlay();

	// Le propriétaire du composant = la créature. Les créatures sont des ACharacter.
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character)
	{
		return;
	}
	UCharacterMovementComponent* Movement = Character->GetCharacterMovement();

	switch (Role)
	{
	case EHPCreatureRole::Runner:
		Character->SetActorScale3D(Character->GetActorScale3D() * RunnerScaleMultiplier);
		if (Movement)
		{
			Movement->MaxWalkSpeed *= RunnerSpeedMultiplier;
		}
		break;

	case EHPCreatureRole::Flyer:
		if (Movement)
		{
			// Mode vol : plus de gravité, déplacement libre en 3D.
			Movement->SetMovementMode(MOVE_Flying);
			Movement->MaxFlySpeed = FlySpeed;
			Movement->BrakingDecelerationFlying = 2000.0f;
		}
		// Décollage : on le monte en l'air au spawn.
		Character->AddActorWorldOffset(FVector(0.0f, 0.0f, FlyTakeoffHeight));
		break;

	default:
		break;
	}

	UE_LOG(LogTemp, Display, TEXT("[HostilePlanet] Creature spawn - Role=%d"), static_cast<int32>(Role));
}
