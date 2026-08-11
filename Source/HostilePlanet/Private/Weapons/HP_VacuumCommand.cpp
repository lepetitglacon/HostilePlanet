#include "Weapons/HP_VacuumCommand.h"

#include "Weapons/HP_VacuumCleaner.h"
#include "Weapons/HP_VacuumCleanerDescriptor.h"

#include "Command/CommandSender.h"
#include "FGCharacterPlayer.h"
#include "FGInventoryComponent.h"
#include "FGPlayerController.h"
#include "GameFramework/Pawn.h"

namespace
{
	/** Retrouve le vacuum actuellement équipé par le joueur (ou nullptr). */
	AHP_VacuumCleaner* FindEquippedVacuum(AFGCharacterPlayer* Player)
	{
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			if (AHP_VacuumCleaner* Vacuum = Cast<AHP_VacuumCleaner>(Equipment))
			{
				return Vacuum;
			}
		}
		return nullptr;
	}
}

AHP_VacuumCommand::AHP_VacuumCommand()
{
	CommandName = TEXT("vacuum");
	Usage = FText::FromString(TEXT(
		"/vacuum give - met un vacuum cleaner dans l'inventaire\n"
		"/vacuum radius [cm] - lit/regle le rayon d'aspiration de l'outil equipe\n"
		"/vacuum grip - lit le calage du mesh ; grip offset X Y Z | grip rot P Y R le regle"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_VacuumCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	AFGCharacterPlayer* Character = PlayerController ? Cast<AFGCharacterPlayer>(PlayerController->GetPawn()) : nullptr;
	if (!Character)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur incarne."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// ---------- /vacuum give ----------
	if (Arguments[0].Equals(TEXT("give"), ESearchCase::IgnoreCase))
	{
		UFGInventoryComponent* Inventory = Character->GetInventory();
		const int32 Added = Inventory
			? Inventory->AddStack(FInventoryStack(1, UHP_VacuumCleanerDescriptor::StaticClass()), /*allowPartialAdd=*/true)
			: 0;
		if (Added <= 0)
		{
			Sender->SendChatMessage(TEXT("Inventaire plein : impossible d'y mettre le vacuum."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}
		Sender->SendChatMessage(TEXT("Vacuum cleaner ajoute a l'inventaire. Maintiens le tir pour aspirer."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// ---------- les sous-commandes suivantes agissent sur le vacuum EQUIPE ----------
	AHP_VacuumCleaner* Vacuum = FindEquippedVacuum(Character);
	if (!Vacuum)
	{
		Sender->SendChatMessage(TEXT("Aucun vacuum en main. /vacuum give, puis equipe-le."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments[0].Equals(TEXT("radius"), ESearchCase::IgnoreCase))
	{
		if (Arguments.Num() >= 2)
		{
			Vacuum->SetSuctionRadius(FMath::Clamp(FCString::Atof(*Arguments[1]), 100.f, 10000.f));
		}
		Sender->SendChatMessage(
			FString::Printf(TEXT("Rayon d'aspiration : %.0f cm."), Vacuum->SuctionRadius), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[0].Equals(TEXT("grip"), ESearchCase::IgnoreCase))
	{
		if (Arguments.Num() >= 5 && Arguments[1].Equals(TEXT("offset"), ESearchCase::IgnoreCase))
		{
			Vacuum->SetGripOffset(FVector(
				FCString::Atof(*Arguments[2]), FCString::Atof(*Arguments[3]), FCString::Atof(*Arguments[4])));
		}
		else if (Arguments.Num() >= 5 && Arguments[1].Equals(TEXT("rot"), ESearchCase::IgnoreCase))
		{
			Vacuum->SetGripRotation(FRotator(
				FCString::Atof(*Arguments[2]), FCString::Atof(*Arguments[3]), FCString::Atof(*Arguments[4])));
		}
		const FVector Offset = Vacuum->GetGripOffset();
		const FRotator Rotation = Vacuum->GetGripRotation();
		Sender->SendChatMessage(
			FString::Printf(TEXT("Grip : offset (%.1f, %.1f, %.1f) cm, rot (P %.1f, Y %.1f, R %.1f)."),
				Offset.X, Offset.Y, Offset.Z, Rotation.Pitch, Rotation.Yaw, Rotation.Roll),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(Usage.ToString(), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}
