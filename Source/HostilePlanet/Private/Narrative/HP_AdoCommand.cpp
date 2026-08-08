#include "Narrative/HP_AdoCommand.h"

#include "Narrative/HP_VoiceSubsystem.h"
#include "Command/CommandSender.h"

AHP_AdoCommand::AHP_AdoCommand()
{
	CommandName = TEXT("ado");
	Usage = FText::FromString(TEXT("/ado [replique] - fait parler ADO tout de suite (defaut : Intro)"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_AdoCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	const FString LineId = Arguments.Num() > 0 ? Arguments[0] : TEXT("Intro");

	if (!AHP_VoiceSubsystem::PlayLine(GetWorld(), LineId))
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("ADO muet : MSG_HostilePlanet_ADO_%s introuvable, ou UI pas prete."), *LineId),
			FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(FString::Printf(TEXT("ADO : %s"), *LineId), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
