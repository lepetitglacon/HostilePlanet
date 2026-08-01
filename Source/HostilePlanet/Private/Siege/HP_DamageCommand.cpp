#include "Siege/HP_DamageCommand.h"

#include "Siege/HP_BuildingHealthComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "Buildables/FGBuildable.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

AHP_DamageCommand::AHP_DamageCommand()
{
	CommandName = TEXT("dmg");
	Usage = FText::FromString(TEXT("/dmg <n> - inflige n degats au batiment vise (le detruit a 0 HP)"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_DamageCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Joueur à pied (le cast échoue en véhicule).
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	if (!Player)
	{
		Sender->SendChatMessage(TEXT("Tu dois etre a pied pour viser un batiment."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// Line trace depuis la caméra vers ce que le joueur regarde.
	const FVector Start = Player->GetCameraComponentWorldLocation();
	const FVector End = Start + Player->GetCameraComponentForwardVector() * AimReach;

	FCollisionQueryParams QueryParams;
	QueryParams.AddIgnoredActor(Player);

	FHitResult Hit;
	World->LineTraceSingleByChannel(Hit, Start, End, ECC_Visibility, QueryParams);

	AFGBuildable* Buildable = Cast<AFGBuildable>(Hit.GetActor());
	if (!Buildable)
	{
		Sender->SendChatMessage(TEXT("Aucun batiment vise. Regarde une structure et reessaie."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const float Amount = FCString::Atof(*Arguments[0]);

	UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::FindOrAdd(Buildable);
	if (!Health)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	const bool bDestroyed = Health->ApplyDamage(Amount);

	if (bDestroyed)
	{
		Sender->SendChatMessage(TEXT("Batiment detruit !"), FLinearColor::Green);
	}
	else
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Batiment : %.0f / %.0f HP"), Health->GetHealth(), Health->GetMaxHealth()),
			FLinearColor::Yellow);
	}

	return EExecutionStatus::COMPLETED;
}
