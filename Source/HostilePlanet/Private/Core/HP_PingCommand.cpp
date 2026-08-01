#include "Core/HP_PingCommand.h"

#include "Command/CommandSender.h"

AHP_PingCommand::AHP_PingCommand()
{
	CommandName = TEXT("hp");
	Usage = FText::FromString(TEXT("/hp - verifie que le mod Hostile Planet est bien charge"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus AHP_PingCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	Sender->SendChatMessage(TEXT("Hostile Planet actif ✓  (POC v0 - commande /hp OK)"), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
