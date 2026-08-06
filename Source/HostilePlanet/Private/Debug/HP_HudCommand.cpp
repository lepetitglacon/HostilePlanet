#include "Debug/HP_HudCommand.h"

#include "Debug/HP_DebugHud.h"
#include "Command/CommandSender.h"

AHP_HudCommand::AHP_HudCommand()
{
	CommandName = TEXT("hud");
	Usage = FText::FromString(TEXT("/hud [on|off|list|<section> on|off] - HUD de debug"));
	MinNumberOfArguments = 0;

	// Le HUD est un widget LOCAL : il n'a de sens que pour un joueur devant un écran.
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_HudCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	// Sans argument : bascule. Retaper la même commande est plus rapide que de se souvenir de
	// l'état courant (même choix que /threat grid show).
	if (Arguments.Num() == 0)
	{
		const bool bNext = !FHP_DebugHud::IsShown();
		FHP_DebugHud::Show(this, bNext);
		Sender->SendChatMessage(bNext ? TEXT("HUD debug ON.") : TEXT("HUD debug OFF."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const FString First = Arguments[0].ToLower();

	if (First == TEXT("on") || First == TEXT("off"))
	{
		const bool bShow = (First == TEXT("on"));
		FHP_DebugHud::Show(this, bShow);
		Sender->SendChatMessage(bShow ? TEXT("HUD debug ON.") : TEXT("HUD debug OFF."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (First == TEXT("list"))
	{
		TArray<TPair<FName, bool>> Sections;
		FHP_DebugHud::GetSections(Sections);

		if (Sections.Num() == 0)
		{
			Sender->SendChatMessage(TEXT("Aucune section declaree."), FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("HUD %s - %d section(s) :"),
				FHP_DebugHud::IsShown() ? TEXT("ON") : TEXT("OFF"), Sections.Num()),
			FLinearColor::Green);

		for (const TPair<FName, bool>& Section : Sections)
		{
			Sender->SendChatMessage(
				FString::Printf(TEXT("  %s : %s"), *Section.Key.ToString(),
					Section.Value ? TEXT("on") : TEXT("off")),
				Section.Value ? FLinearColor::Green : FLinearColor::Gray);
		}
		return EExecutionStatus::COMPLETED;
	}

	// Sinon : premier argument = nom de section.
	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Usage : /hud %s on|off"), *First),
			FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	const bool bEnable = (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));
	if (!FHP_DebugHud::SetSectionEnabled(FName(*First), bEnable))
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Section inconnue '%s'. Voir /hud list."), *First),
			FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Section '%s' -> %s"), *First, bEnable ? TEXT("on") : TEXT("off")),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}
