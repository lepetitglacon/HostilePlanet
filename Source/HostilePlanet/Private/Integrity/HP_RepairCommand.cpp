#include "Integrity/HP_RepairCommand.h"

#include "Integrity/HP_MaintenanceKitDescriptor.h"
#include "Siege/HP_BuildingHealthComponent.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "Buildables/FGBuildable.h"
#include "FGBuildableSubsystem.h"
#include "Engine/World.h"
#include "CollisionQueryParams.h"

AHP_RepairCommand::AHP_RepairCommand()
{
	CommandName = TEXT("repair");
	Usage = FText::FromString(TEXT("/repair - repare le batiment vise (coute des kits) | /repair all - tout, gratuit | /repair cost - le prix sans payer"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_RepairCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	UWorld* World = GetWorld();
	if (!World)
	{
		return EExecutionStatus::UNCOMPLETED;
	}

	// --- /repair all : le cheat d'enchainement (#52) -------------------------
	if (Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("all"), ESearchCase::IgnoreCase))
	{
		AFGBuildableSubsystem* BuildableSub = AFGBuildableSubsystem::Get(World);
		if (!BuildableSub)
		{
			return EExecutionStatus::UNCOMPLETED;
		}

		int32 Repaired = 0;
		for (AFGBuildable* Buildable : BuildableSub->GetAllBuildablesRef())
		{
			// On LIT sans creer : reparer « tout » ne doit pas attacher un composant aux milliers
			// de batiments intacts qui n'en ont jamais eu besoin.
			UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Buildable);
			if (Health && Health->GetIntegrity() < 1.f)
			{
				Health->SetIntegrity(1.f);
				++Repaired;
			}
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("%d batiment(s) remis a 100 %% (gratuit : cheat)."), Repaired),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// --- Visee ---------------------------------------------------------------
	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	if (!Player)
	{
		Sender->SendChatMessage(TEXT("Tu dois etre a pied pour viser un batiment."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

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

	UHP_BuildingHealthComponent* Health = UHP_BuildingHealthComponent::Find(Buildable);
	const float Integrity = Health ? Health->GetIntegrity() : 1.f;

	// --- /repair cost : le prix, sans rien payer -----------------------------
	const bool bCostOnly = Arguments.Num() >= 1 && Arguments[0].Equals(TEXT("cost"), ESearchCase::IgnoreCase);
	if (bCostOnly || Integrity >= 1.f)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("%s : integrite %.0f %% | remise a neuf complete = %d kit(s) | ici et maintenant = %d kit(s)"),
				*Buildable->GetName(), Integrity * 100.f,
				UHP_BuildingHealthComponent::GetFullRepairCostInKits(Buildable),
				Health ? Health->GetRepairCostInKits() : 0),
			Integrity >= 1.f ? FLinearColor::Yellow : FLinearColor::White);

		if (!bCostOnly)
		{
			Sender->SendChatMessage(TEXT("Ce batiment est intact, rien a reparer."), FLinearColor::Yellow);
		}
		return EExecutionStatus::COMPLETED;
	}

	// --- Paiement ------------------------------------------------------------
	UFGInventoryComponent* Inventory = Player->GetInventory();
	if (!Inventory)
	{
		Sender->SendChatMessage(TEXT("Inventaire introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const int32 Cost = Health->GetRepairCostInKits();
	const int32 Owned = Inventory->GetNumItems(UHP_MaintenanceKitDescriptor::StaticClass());

	if (Owned < Cost)
	{
		// On dit le prix ET ce qu'on a : « pas assez » sans chiffre oblige a aller compter soi-meme.
		Sender->SendChatMessage(
			FString::Printf(TEXT("Il faut %d kit(s) de maintenance, tu en as %d."), Cost, Owned),
			FLinearColor::Red);
		return EExecutionStatus::COMPLETED;
	}

	Inventory->Remove(UHP_MaintenanceKitDescriptor::StaticClass(), Cost);
	Health->SetIntegrity(1.f);

	Sender->SendChatMessage(
		FString::Printf(TEXT("Repare a 100 %% pour %d kit(s). Reste %d."),
			Cost, Owned - Cost),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
