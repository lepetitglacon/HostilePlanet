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
	Usage = FText::FromString(TEXT("/radar [probe|mire|full|mats|off|offset x y z|rot p y r|size f|mat n]"));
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

	// Le placement du quad se règle EN JEU, à l'œil : personne ne connaît la position de l'écran
	// dans le repère du mesh du scanner. Les valeurs trouvées seront ensuite écrites en dur — d'où
	// des réglages ABSOLUS, qui se lisent et se recopient.
	if (First == TEXT("offset") || First == TEXT("rot") || First == TEXT("size") || First == TEXT("mat"))
	{
		const auto Arg = [&Arguments](int32 Index) -> float
		{
			return Arguments.IsValidIndex(Index) ? FCString::Atof(*Arguments[Index]) : 0.f;
		};

		if (First == TEXT("offset"))
		{
			FHP_ScannerRadar::SetQuadOffset(FVector(Arg(1), Arg(2), Arg(3)));
		}
		else if (First == TEXT("rot"))
		{
			FHP_ScannerRadar::SetQuadRotation(FRotator(Arg(1), Arg(2), Arg(3)));
		}
		else if (First == TEXT("size"))
		{
			FHP_ScannerRadar::SetQuadScale(Arg(1));
		}
		else
		{
			const int32 Index = Arguments.IsValidIndex(1) ? FCString::Atoi(*Arguments[1]) : 0;
			FHP_ScannerRadar::SetMaterialChoice(Index);
			Sender->SendChatMessage(FString::Printf(TEXT("Materiau %d / %d — regarde le log pour son nom"),
				Index, FHP_ScannerRadar::GetMaterialCount() - 1), FLinearColor::Green);
		}

		Sender->SendChatMessage(FHP_ScannerRadar::GetQuadPlacement(), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	EHP_RadarMode Mode;
	if (First == TEXT("probe"))     { Mode = EHP_RadarMode::Probe; }
	else if (First == TEXT("mire")) { Mode = EHP_RadarMode::Mire; }
	else if (First == TEXT("full")) { Mode = EHP_RadarMode::Full; }
	else if (First == TEXT("off"))  { Mode = EHP_RadarMode::Off; }
	else
	{
		Sender->SendChatMessage(TEXT("Usage : /radar [probe|mire|full|mats|off|offset|rot|size|mat]"), FLinearColor::Red);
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
