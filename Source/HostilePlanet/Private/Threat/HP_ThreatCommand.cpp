#include "Threat/HP_ThreatCommand.h"

#include "Threat/HP_ThreatSubsystem.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_ThreatCommand::AHP_ThreatCommand()
{
	CommandName = TEXT("threat");
	Usage = FText::FromString(TEXT("/threat get|set <n>|add <n>|here - lit ou force le Threat Level"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus AHP_ThreatCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this);
	if (!Threat)
	{
		Sender->SendChatMessage(TEXT("Threat subsystem introuvable (pas encore en jeu ?)."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("get"))
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Threat global = %.1f / %.0f  (auto: %s)"),
				Threat->GetThreat(), Threat->MaxThreat,
				Threat->IsAutoComputeEnabled() ? TEXT("on") : TEXT("off")),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("auto"))
	{
		if (Arguments.Num() < 2)
		{
			Sender->SendChatMessage(TEXT("Usage : /threat auto on|off"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const FString State = Arguments[1].ToLower();
		if (State == TEXT("on"))
		{
			Threat->SetAutoCompute(true);
			Sender->SendChatMessage(
				FString::Printf(TEXT("Calcul auto ON -> Threat = %.1f"), Threat->GetThreat()),
				FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}
		if (State == TEXT("off"))
		{
			Threat->SetAutoCompute(false);
			Sender->SendChatMessage(TEXT("Calcul auto OFF (valeur figee)."), FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		Sender->SendChatMessage(TEXT("Usage : /threat auto on|off"), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	if (SubCommand == TEXT("breakdown"))
	{
		const FHPThreatBreakdown B = Threat->ComputeBreakdown();
		Sender->SendChatMessage(
			FString::Printf(TEXT("Batiments: %d (%.1f) | Elec: %.0f MW (%.1f) | Temps: %.1f h (%.1f) => total %.1f"),
				B.NumBuildings, B.BuildingsContribution,
				B.PowerConsumedMW, B.PowerContribution,
				B.PlaytimeHours, B.PlaytimeContribution,
				B.Total),
			FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("set") || SubCommand == TEXT("add"))
	{
		if (Arguments.Num() < 2)
		{
			Sender->SendChatMessage(
				FString::Printf(TEXT("Usage : /threat %s <nombre>"), *SubCommand),
				FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const float Value = FCString::Atof(*Arguments[1]);
		if (SubCommand == TEXT("set"))
		{
			Threat->SetThreat(Value);
		}
		else
		{
			Threat->AddThreat(Value);
		}

		Sender->SendChatMessage(
			FString::Printf(TEXT("Threat global -> %.1f"), Threat->GetThreat()),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (SubCommand == TEXT("here"))
	{
		AFGPlayerController* PlayerController = Sender->GetPlayer();
		if (!PlayerController)
		{
			Sender->SendChatMessage(TEXT("'/threat here' doit etre lance par un joueur."), FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const FVector Location = PlayerController->GetPawnLocation();
		Sender->SendChatMessage(
			FString::Printf(TEXT("Threat ressenti ici = %.1f"), Threat->GetThreatAtLocation(Location)),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Sous-commande inconnue '%s'. Attendu : get | set <n> | add <n> | here | auto on|off | breakdown"), *SubCommand),
		FLinearColor::Red);
	return EExecutionStatus::BAD_ARGUMENTS;
}
