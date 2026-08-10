#include "Scanner/HP_RadarCommand.h"

#include "Scanner/HP_ScannerRadar.h"
#include "Command/CommandSender.h"

namespace
{
	const TCHAR* ModeLabel(EHP_RadarMode Mode)
	{
		switch (Mode)
		{
		case EHP_RadarMode::Probe: return TEXT("probe (sonde, aucun dessin)");
		case EHP_RadarMode::Mire:  return TEXT("mire (cadran dans le bandeau du jeu)");
		case EHP_RadarMode::Full:  return TEXT("full (cadran sur tout l'ecran)");
		default:                   return TEXT("off (l'ecran appartient au jeu)");
		}
	}
}

AHP_RadarCommand::AHP_RadarCommand()
{
	CommandName = TEXT("radar");
	Usage = FText::FromString(TEXT("/radar [probe|mire|full|mats|off] - ecran du scanner d'objets"));
	MinNumberOfArguments = 0;

	// L'écran est LOCAL : il n'a de sens que pour un joueur qui tient le scanner devant un écran.
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_RadarCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	if (Arguments.Num() == 0)
	{
		Sender->SendChatMessage(FString::Printf(TEXT("Radar : %s"), ModeLabel(FHP_ScannerRadar::GetMode())),
			FLinearColor::Green);

		const FString Probe = FHP_ScannerRadar::GetLastProbe();
		// Pas de relevé = aucun scanner n'a été tenu depuis le lancement. C'est une réponse, pas
		// une panne : le hook ne se déclenche que scanner en main.
		Sender->SendChatMessage(Probe.IsEmpty()
			? TEXT("  aucun releve — sors le scanner d'objets et attends une seconde")
			: FString::Printf(TEXT("  %s"), *Probe),
			Probe.IsEmpty() ? FLinearColor::Yellow : FLinearColor::White);

		return EExecutionStatus::COMPLETED;
	}

	const FString First = Arguments[0].ToLower();

	// `mats` n'est pas un mode : c'est un relevé ponctuel, écrit dans le log du jeu — il sert à
	// savoir sur quel slot poser notre propre matériau d'écran (le canvas du jeu se limite au
	// bandeau de titre, 256x64).
	if (First == TEXT("mats"))
	{
		FHP_ScannerRadar::RequestMaterialDump();
		Sender->SendChatMessage(TEXT("Inventaire des materiaux demande — sors le scanner, puis lis FactoryGame.log"),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	EHP_RadarMode Mode;
	if (First == TEXT("probe"))     { Mode = EHP_RadarMode::Probe; }
	else if (First == TEXT("mire")) { Mode = EHP_RadarMode::Mire; }
	else if (First == TEXT("full")) { Mode = EHP_RadarMode::Full; }
	else if (First == TEXT("off"))  { Mode = EHP_RadarMode::Off; }
	else
	{
		Sender->SendChatMessage(TEXT("Usage : /radar [probe|mire|full|mats|off]"), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	FHP_ScannerRadar::SetMode(Mode);
	Sender->SendChatMessage(FString::Printf(TEXT("Radar : %s"), ModeLabel(Mode)), FLinearColor::Green);

	if (Mode != EHP_RadarMode::Off)
	{
		Sender->SendChatMessage(TEXT("  sors le scanner d'objets, puis /radar pour le releve"),
			FLinearColor::Gray);
	}

	return EExecutionStatus::COMPLETED;
}
