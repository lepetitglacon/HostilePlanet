#include "Threat/HP_ThreatCommand.h"

#include "Threat/HP_ThreatSubsystem.h"
#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_ThreatCommand::AHP_ThreatCommand()
{
	CommandName = TEXT("threat");
	Usage = FText::FromString(TEXT("/threat get|set <n>|add <n>|here|grid - lit ou force le Threat Level"));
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

	if (SubCommand == TEXT("grid"))
	{
		const FString Mode = (Arguments.Num() >= 2) ? Arguments[1].ToLower() : FString();

		if (Mode == TEXT("show"))
		{
			// Sans argument : bascule. Taper deux fois la même commande pour allumer puis
			// éteindre est plus rapide que de se souvenir de l'état courant.
			const bool bEnable = (Arguments.Num() >= 3)
				? (Arguments[2].ToLower() == TEXT("on") || Arguments[2] == TEXT("1"))
				: !Threat->IsGridDebugDrawEnabled();

			Threat->SetGridDebugDraw(bEnable);
			Sender->SendChatMessage(
				bEnable
					? FString::Printf(TEXT("Calque grille ON (%d cellules) : gris = pas de donnees, vert -> jaune -> rouge = menace (rouge a %.0f). Ta cellule = celle avec des parois."),
						(2 * Threat->GridDebugRadiusCells + 1) * (2 * Threat->GridDebugRadiusCells + 1),
						Threat->GridDebugFootprintForRed)
					: FString(TEXT("Calque grille OFF.")),
				FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		if (Mode == TEXT("rebuild"))
		{
			Threat->RebuildGrid();
			Sender->SendChatMessage(
				FString::Printf(TEXT("Grille reconstruite : %d cellules."), Threat->GetGrid().NumCells()),
				FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		const FHP_ThreatGrid& Grid = Threat->GetGrid();

		// Cellule du joueur : sert de repère (« la ligne marquée <- toi, c'est là où je suis »).
		// Facultative — la commande reste utilisable depuis la console d'un serveur.
		bool bHasPlayerCell = false;
		FIntPoint PlayerCell(0, 0);
		if (AFGPlayerController* GridPlayerController = Sender->GetPlayer())
		{
			PlayerCell = FHP_ThreatGrid::LocationToCell(GridPlayerController->GetPawnLocation());
			bHasPlayerCell = true;
		}

		if (Mode == TEXT("here"))
		{
			if (!bHasPlayerCell)
			{
				Sender->SendChatMessage(TEXT("'/threat grid here' doit etre lance par un joueur."), FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}

			const FHP_ThreatCell* Cell = Grid.Find(PlayerCell);
			if (!Cell)
			{
				// Cellule absente = jamais rien construit ici. Ce n'est pas une erreur : c'est
				// exactement ce que le stockage creux doit donner en pleine nature.
				Sender->SendChatMessage(
					FString::Printf(TEXT("Cellule (%d,%d) : vide (rien construit ici)."), PlayerCell.X, PlayerCell.Y),
					FLinearColor::Yellow);
				return EExecutionStatus::COMPLETED;
			}

			Sender->SendChatMessage(
				FString::Printf(TEXT("Cellule (%d,%d) : %d bat | %.0f/%.0f MW reel/nom | empreinte %.2f | z %.0f..%.0f"),
					PlayerCell.X, PlayerCell.Y,
					Cell->NumBuildables, Cell->PowerActiveMW, Cell->PowerNominalMW, Cell->Footprint,
					Cell->bHasExtent ? Cell->MinZ : 0.f,
					Cell->bHasExtent ? Cell->MaxZ : 0.f),
				FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		if (Grid.NumCells() <= 0)
		{
			Sender->SendChatMessage(
				TEXT("Grille vide : aucun batiment place (ou grille pas encore calculee)."),
				FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		// Tri par empreinte décroissante : la question posée à cette commande est « où est-ce que
		// je pèse le plus ? », pas « qu'y a-t-il en (3,-7) ». L'ordre d'itération d'une TMap n'a
		// de toute façon aucun sens pour un humain.
		TArray<TPair<FIntPoint, FHP_ThreatCell>> Sorted;
		Sorted.Reserve(Grid.NumCells());
		for (const TPair<FIntPoint, FHP_ThreatCell>& Pair : Grid.GetCells())
		{
			Sorted.Add(Pair);
		}
		Sorted.Sort([](const TPair<FIntPoint, FHP_ThreatCell>& A, const TPair<FIntPoint, FHP_ThreatCell>& B)
		{
			return A.Value.Footprint > B.Value.Footprint;
		});

		// Plafond de lignes : le chat n'est pas un fichier de log. `all` en montre plus, mais
		// borne quand même — une grosse base fait des centaines de cellules.
		const int32 MaxLines = (Mode == TEXT("all")) ? 20 : 8;

		Sender->SendChatMessage(
			FString::Printf(TEXT("Grille : %d cellules | empreinte totale %.2f | cellule joueur %s"),
				Grid.NumCells(), Grid.SumFootprint(),
				bHasPlayerCell ? *FString::Printf(TEXT("(%d,%d)"), PlayerCell.X, PlayerCell.Y) : TEXT("-")),
			FLinearColor::Green);

		const int32 Shown = FMath::Min(MaxLines, Sorted.Num());
		for (int32 Index = 0; Index < Shown; ++Index)
		{
			const FIntPoint& Key = Sorted[Index].Key;
			const FHP_ThreatCell& Cell = Sorted[Index].Value;
			const bool bIsPlayerCell = bHasPlayerCell && Key == PlayerCell;

			Sender->SendChatMessage(
				FString::Printf(TEXT("(%d,%d) %d bat | %.0f/%.0f MW | emp %.2f%s"),
					Key.X, Key.Y, Cell.NumBuildables, Cell.PowerActiveMW, Cell.PowerNominalMW, Cell.Footprint,
					bIsPlayerCell ? TEXT("   <- toi") : TEXT("")),
				bIsPlayerCell ? FLinearColor::Green : FLinearColor::Yellow);
		}

		if (Sorted.Num() > Shown)
		{
			Sender->SendChatMessage(
				FString::Printf(TEXT("... %d cellules de plus (%s)."),
					Sorted.Num() - Shown,
					(Mode == TEXT("all")) ? TEXT("plafond d'affichage") : TEXT("/threat grid all")),
				FLinearColor::Gray);
		}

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

		// On montre les DEUX termes, pas seulement le total : « 42 » ne dit pas si c'est parce
		// que le joueur est avancé (socle global) ou parce qu'il campe sur une raffinerie
		// (pression locale) — et c'est toute la question que cette commande sert à trancher.
		Sender->SendChatMessage(
			FString::Printf(TEXT("Threat ici = %.1f  (global %.1f + local %.1f)"),
				Threat->GetThreatAtLocation(Location),
				Threat->GetThreat(),
				Threat->GetLocalFootprint(Location) * Threat->WeightLocalPressure),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("Sous-commande inconnue '%s'. Attendu : get | set <n> | add <n> | here | auto on|off | breakdown | grid [all|here|show|rebuild]"), *SubCommand),
		FLinearColor::Red);
	return EExecutionStatus::BAD_ARGUMENTS;
}
