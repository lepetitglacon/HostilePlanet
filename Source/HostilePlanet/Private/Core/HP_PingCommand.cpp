#include "Core/HP_PingCommand.h"

#include "Weapons/HP_PrecisionRifle.h"
#include "Weapons/HP_PrecisionRifleAmmo.h"

#include "Command/CommandSender.h"
#include "Equipment/FGEquipment.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"

AHP_PingCommand::AHP_PingCommand()
{
	CommandName = TEXT("hp");
	Usage = FText::FromString(TEXT("/hp [rifle] - /hp seul verifie que le mod est charge, /hp rifle donne le fusil de precision"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus AHP_PingCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	// Sans argument : ping.
	if (Arguments.Num() == 0)
	{
		Sender->SendChatMessage(TEXT("Hostile Planet actif ✓  (POC v0 - commande /hp OK)"), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[0].Equals(TEXT("rifle"), ESearchCase::IgnoreCase))
	{
		return HandleRifle(Sender, Arguments);
	}

	Sender->SendChatMessage(TEXT("Sous-commande inconnue. Usage : /hp [rifle]"), FLinearColor::Red);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_PingCommand::HandleRifle(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette sous-commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	if (!Player)
	{
		Sender->SendChatMessage(TEXT("Tu dois etre a pied pour recevoir une arme."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /hp rifle status : diagnostic. Sert a savoir POURQUOI le tir ne part pas,
	// plutot que de deviner : CanFire() echoue en silence, sans le moindre log.
	if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("status"), ESearchCase::IgnoreCase))
	{
		AHP_PrecisionRifle* Rifle = nullptr;
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			if (AHP_PrecisionRifle* Candidate = Cast<AHP_PrecisionRifle>(Equipment))
			{
				Rifle = Candidate;
				break;
			}
		}

		if (!Rifle)
		{
			Sender->SendChatMessage(
				TEXT("Aucun fusil de precision equipe (glisse-le dans un slot de main)."),
				FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		const FString Report = FString::Printf(
			TEXT("rifle: chargeur %d/%d | reserve %d | equipe %d | etat %d | attache %d"),
			Rifle->GetCurrentAmmo(),
			Rifle->GetMagSize(),
			Rifle->GetSpareAmmunition(UHP_PrecisionRifleAmmo::StaticClass()),
			Rifle->IsEquipped() ? 1 : 0,
			static_cast<int32>(Rifle->GetWeaponState()),
			(Rifle->GetRootComponent() && Rifle->GetRootComponent()->GetAttachParent()) ? 1 : 0);

		Sender->SendChatMessage(Report, FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	FString Report;
	if (!AHP_PrecisionRifle::GiveTo(Player, Report))
	{
		Sender->SendChatMessage(Report, FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(Report, FLinearColor::Green);
	Sender->SendChatMessage(
		TEXT("S'il est dans l'inventaire, glisse-le dans un slot de main. Puis R pour recharger."),
		FLinearColor::White
	);

	return EExecutionStatus::COMPLETED;
}
