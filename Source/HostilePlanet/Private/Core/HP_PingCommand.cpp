#include "Core/HP_PingCommand.h"

#include "Fauna/HP_FaunaDirector.h"
#include "Weapons/HP_PrecisionRifle.h"
#include "Weapons/HP_PrecisionRifleAmmo.h"

#include "Command/CommandSender.h"
#include "Equipment/FGEquipment.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"

AHP_PingCommand::AHP_PingCommand()
{
	CommandName = TEXT("hp");
	Usage = FText::FromString(TEXT("/hp [on|off|rifle] - etat du mod ; on|off allume/eteint TOUTE la faune ; rifle donne le fusil de precision"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus AHP_PingCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);

	if (Arguments.Num() >= 1)
	{
		const FString Action = Arguments[0].ToLower();
		if (Action == TEXT("on") || Action == TEXT("off"))
		{
			if (!Fauna)
			{
				Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}

			const bool bOn = (Action == TEXT("on"));

			// Le message part AVANT l'action, comme partout : si l'allumage plante, le chat aura
			// montre qu'on en est la.
			Sender->SendChatMessage(
				bOn ? TEXT("Allumage de toute la faune (inventaire + coupure vanilla + peuplement + fenetre)...")
					: TEXT("Extinction de toute la faune (re-absorption, spawn rendu au jeu)..."),
				FLinearColor::Yellow);

			Fauna->SetMasterEnabled(bOn);

			if (bOn)
			{
				Sender->SendChatMessage(FString::Printf(
					TEXT("Faune ON : %d groupes, %d mobs. Retenu en sauvegarde — plus besoin de le retaper apres un chargement."),
					Fauna->GetGroupCount(), Fauna->GetTotalMobCount()), FLinearColor::Green);
			}
			else
			{
				Sender->SendChatMessage(
					TEXT("Faune OFF : tout est redevenu numerique, le jeu spawne a nouveau. Retenu en sauvegarde."),
					FLinearColor::Green);
			}
			return EExecutionStatus::COMPLETED;
		}

		if (Action == TEXT("rifle"))
		{
			return HandleRifle(Sender, Arguments);
		}

		Sender->SendChatMessage(TEXT("Usage : /hp [on|off|rifle]"), FLinearColor::Yellow);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	// Sans argument : le ping historique, plus l'etat du maitre et des quatre leviers — c'est la
	// reponse a « pourquoi il ne se passe rien ? » sans avoir a connaitre /fauna.
	Sender->SendChatMessage(TEXT("Hostile Planet charge."), FLinearColor::Green);
	if (Fauna)
	{
		Sender->SendChatMessage(FString::Printf(
			TEXT("maitre faune : %s — inventaire %s, vanilla %s, peuplement %s, fenetre %s"),
			Fauna->IsMasterEnabled() ? TEXT("ON") : TEXT("OFF (/hp on)"),
			Fauna->IsActive() ? TEXT("on") : TEXT("off"),
			Fauna->IsVanillaSpawnEnabled() ? TEXT("libre") : TEXT("coupe"),
			Fauna->IsPopulatingGroups() ? TEXT("on") : TEXT("off"),
			Fauna->IsWindowEnabled() ? TEXT("on") : TEXT("off")), FLinearColor::White);
	}
	return EExecutionStatus::COMPLETED;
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
