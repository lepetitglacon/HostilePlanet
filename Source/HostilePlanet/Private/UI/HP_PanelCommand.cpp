#include "UI/HP_PanelCommand.h"

#include "UI/HP_DevPanel.h"
#include "Command/CommandSender.h"

AHP_PanelCommand::AHP_PanelCommand()
{
	CommandName = TEXT("panel");
	Usage = FText::FromString(TEXT("/panel [on|off] - panneau de dev a onglets (raccourci : F7)"));
	MinNumberOfArguments = 0;

	// Le panneau est un widget LOCAL : il n'a de sens que pour un joueur devant un écran.
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_PanelCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	bool bShow;

	if (Arguments.Num() == 0)
	{
		bShow = !FHP_DevPanel::IsShown();
	}
	else
	{
		const FString First = Arguments[0].ToLower();
		if (First != TEXT("on") && First != TEXT("off"))
		{
			Sender->SendChatMessage(TEXT("Usage : /panel [on|off]"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
		bShow = (First == TEXT("on"));
	}

	FHP_DevPanel::Show(this, bShow);

	Sender->SendChatMessage(
		bShow ? TEXT("Panneau de dev ouvert (Echap pour fermer).") : TEXT("Panneau de dev ferme."),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}
