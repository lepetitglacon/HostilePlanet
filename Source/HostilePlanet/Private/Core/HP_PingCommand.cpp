#include "Core/HP_PingCommand.h"

#include "Fauna/HP_FaunaDirector.h"

#include "Command/CommandSender.h"

AHP_PingCommand::AHP_PingCommand()
{
	CommandName = TEXT("hp");
	Usage = FText::FromString(TEXT("/hp [on|off] - etat du mod ; on|off allume/eteint TOUTE la faune d'un coup (retenu en sauvegarde)"));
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

		Sender->SendChatMessage(TEXT("Usage : /hp [on|off]"), FLinearColor::Yellow);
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
