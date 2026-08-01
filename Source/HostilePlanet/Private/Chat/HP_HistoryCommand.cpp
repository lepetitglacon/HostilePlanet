#include "Chat/HP_HistoryCommand.h"

#include "Chat/HP_ChatDevSubsystem.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_HistoryCommand::AHP_HistoryCommand()
{
	CommandName = TEXT("hist");
	Usage = FText::FromString(TEXT("/hist [clear] - affiche (ou vide) l'historique des commandes du chat"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true; // besoin d'un joueur local pour retrouver la GameInstance client
}

EExecutionStatus AHP_HistoryCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AFGPlayerController* PC = Sender->GetPlayer();
	UHP_ChatDevSubsystem* Sub = UHP_ChatDevSubsystem::Get(PC);
	if (!Sub)
	{
		Sender->SendChatMessage(TEXT("Chat dev subsystem introuvable (pas encore en jeu ?)."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() > 0 && Arguments[0].ToLower() == TEXT("clear"))
	{
		Sub->ClearHistory();
		Sender->SendChatMessage(TEXT("Historique vidé."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const TArray<FString>& History = Sub->GetHistory();
	if (History.Num() == 0)
	{
		Sender->SendChatMessage(TEXT("Historique vide. Envoie quelques commandes puis retente."), FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(FString::Printf(TEXT("Historique (%d) — du plus ancien au plus récent :"), History.Num()), FLinearColor::Green);
	for (int32 i = 0; i < History.Num(); ++i)
	{
		Sender->SendChatMessage(FString::Printf(TEXT("  %2d. %s"), i + 1, *History[i]), FLinearColor::White);
	}
	return EExecutionStatus::COMPLETED;
}
