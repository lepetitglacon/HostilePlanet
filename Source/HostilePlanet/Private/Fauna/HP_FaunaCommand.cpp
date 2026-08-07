#include "Fauna/HP_FaunaCommand.h"

#include "Fauna/HP_FaunaDirector.h"

#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_FaunaCommand::AHP_FaunaCommand()
{
	CommandName = TEXT("fauna");
	Usage = FText::FromString(TEXT("/fauna kill [rayon_m] | vanilla [on|off] | list | on | off | sweep | pop [on|off] | diag"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_FaunaCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("kill"))    return HandleKill(Sender, Arguments);
	if (SubCommand == TEXT("list"))    return HandleList(Sender);
	if (SubCommand == TEXT("on"))      return HandleActive(Sender, true);
	if (SubCommand == TEXT("off"))     return HandleActive(Sender, false);
	if (SubCommand == TEXT("sweep"))   return HandleSweep(Sender);
	if (SubCommand == TEXT("vanilla")) return HandleVanilla(Sender, Arguments);
	if (SubCommand == TEXT("pop"))     return HandlePop(Sender, Arguments);
	if (SubCommand == TEXT("diag"))    return HandleDiag(Sender);

	Sender->SendChatMessage(TEXT("Usage : /fauna kill [rayon_m] | vanilla [on|off] | list | on | off | sweep | pop [on|off] | diag"), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_FaunaCommand::HandleList(UCommandSender* Sender)
{
	const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	for (const FString& Line : Fauna->GetReport())
	{
		Sender->SendChatMessage(Line, FLinearColor::White);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleActive(UCommandSender* Sender, bool bActive)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Le message part AVANT l'action : si l'activation plante le jeu, le chat aura eu le temps de
	// montrer qu'on en est là, et le log aussi. C'est tout l'intérêt d'allumer a la main.
	Sender->SendChatMessage(
		bActive ? TEXT("Activation de l'inventaire (delegues + balayage)...") : TEXT("Extinction de l'inventaire..."),
		FLinearColor::Yellow);

	Fauna->SetActive(bActive);

	if (bActive)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Inventaire ACTIF : %d spawners connus apres le premier balayage."),
				Fauna->GetKnownSpawnerCount()),
			FLinearColor::Green);
	}
	else
	{
		Sender->SendChatMessage(TEXT("Inventaire ETEINT : plus de delegues, plus de balayage."), FLinearColor::Green);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleSweep(UCommandSender* Sender)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// UN balayage, sans rien allumer d'autre : c'est le test le plus isole du chantier. Si le jeu
	// plante ici, le coupable est le parcours des spawners, et pas les delegues ni les hooks.
	Sender->SendChatMessage(TEXT("Balayage unique..."), FLinearColor::Yellow);

	const int32 Seen = Fauna->SweepOnce();

	Sender->SendChatMessage(
		FString::Printf(TEXT("Balayage OK : %d spawners valides, %d connus au total."),
			Seen, Fauna->GetKnownSpawnerCount()),
		FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleKill(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	FVector Center = FVector::ZeroVector;
	float RadiusCm = 0.f; // 0 = pas de limite

	if (Arguments.Num() >= 2)
	{
		const float Meters = FCString::Atof(*Arguments[1]);
		if (Meters > 0.f)
		{
			RadiusCm = Meters * 100.f;
			if (const AFGPlayerController* PlayerController = Sender->GetPlayer())
			{
				Center = PlayerController->GetPawnLocation();
			}
		}
	}

	const AHP_FaunaDirector::FKillReport Report = Fauna->KillHostileCreatures(Center, RadiusCm);

	Sender->SendChatMessage(
		FString::Printf(TEXT("%d creature(s) hostile(s) detruite(s)%s."),
			Report.Killed,
			RadiusCm > 0.f ? *FString::Printf(TEXT(" dans %.0f m"), RadiusCm / 100.f) : TEXT(" (toutes les chargees)")),
		Report.Killed > 0 ? FLinearColor::Green : FLinearColor::Yellow);

	// LE DÉTAIL EST AFFICHÉ MÊME QUAND TOUT VA BIEN. « 0 detruites » a trois causes possibles —
	// aucune créature chargée, toutes jugées passives, ou `Destroy()` refusé — indiscernables sans
	// ces compteurs. C'est exactement ce qui a manqué au premier essai, où le filtre de classe
	// rejetait tout en silence.
	Sender->SendChatMessage(
		FString::Printf(TEXT("  vues %d | passives epargnees %d | hors rayon %d | refus de destruction %d"),
			Report.Seen, Report.Passive, Report.OutOfRange, Report.Failed),
		FLinearColor(0.6f, 0.6f, 0.6f));

	if (Report.Seen == 0)
	{
		Sender->SendChatMessage(
			TEXT("  Aucune creature chargee dans le monde : rien a tuer ici."),
			FLinearColor::Yellow);
	}
	else if (Report.Killed == 0 && Report.Passive == Report.Seen)
	{
		Sender->SendChatMessage(
			TEXT("  Toutes jugees PASSIVES : le critere d'hostilite ne reconnait pas ces creatures."),
			FLinearColor::Red);
	}
	else if (Report.Failed > 0)
	{
		Sender->SendChatMessage(
			TEXT("  Destroy() a ete REFUSE : les creatures resistent a la destruction, il faudra passer par les degats."),
			FLinearColor::Red);
	}

	// Sans ce rappel, on efface la faune, on la voit revenir, et on croit la coupure cassee.
	if (Fauna->IsVanillaSpawnEnabled())
	{
		Sender->SendChatMessage(
			TEXT("  Attention : le spawn vanilla est ON, le jeu va les faire renaitre. /fauna vanilla off d'abord."),
			FLinearColor::Yellow);
	}

	// Seules les créatures CHARGÉES sont concernées : celles des cellules déchargées reviendront
	// telles quelles. Le dire évite de conclure trop vite en explorant.
	Sender->SendChatMessage(
		TEXT("  N'agit que sur les creatures chargees : une zone jamais visitee garde les siennes."),
		FLinearColor(0.6f, 0.6f, 0.6f));

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleVanilla(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// ⚠️ SENS POSITIF : `on` = on LAISSE le jeu se comporter normalement, `off` = le mod coupe ses
	// naissances. L'inverse (le premier jet) faisait de `/fauna vanilla on` un ordre d'extinction —
	// une commande doit dire ce qu'elle allume, pas ce qu'elle empêche.
	// Sans argument : bascule. Même convention que `/nest debug` et `/wave debug`.
	const bool bEnabled = (Arguments.Num() < 2)
		? !Fauna->IsVanillaSpawnEnabled()
		: (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));

	Fauna->SetVanillaSpawnEnabled(bEnabled);

	if (bEnabled)
	{
		Sender->SendChatMessage(
			TEXT("Spawn vanilla ON : le jeu fait naitre sa faune normalement."),
			FLinearColor::Green);
	}
	else
	{
		Sender->SendChatMessage(
			TEXT("Spawn vanilla OFF : le mod annule les naissances du jeu — /fauna list les compte."),
			FLinearColor::Green);
		Sender->SendChatMessage(
			TEXT("  Les creatures deja nees restent : ca empeche de naitre, ca ne tue personne. /fauna kill pour faire le vide."),
			FLinearColor::Yellow);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandlePop(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const bool bZero = (Arguments.Num() < 2)
		? !Fauna->IsZeroingSpawnerPopulation()
		: (Arguments[1].ToLower() == TEXT("on") || Arguments[1] == TEXT("1"));

	Fauna->SetZeroSpawnerPopulation(bZero);

	if (bZero)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("Filet population ON : %d spawners forces a 0."), Fauna->GetZeroedSpawnerCount()),
			FLinearColor::Green);
		// Le renforcement des nids ecrit dans le MEME entier, en sens inverse : le laisser tourner
		// donnerait un resultat qui depend de qui est passe en dernier.
		Sender->SendChatMessage(
			TEXT("  Renforcement des nids coupe (il montait la population, on la met a zero : les deux ne peuvent pas coexister)."),
			FLinearColor::Yellow);
	}
	else
	{
		Sender->SendChatMessage(TEXT("Filet population OFF : populations d'origine rendues."), FLinearColor::Green);
	}

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleDiag(UCommandSender* Sender)
{
	const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		// Le seul cas que le diagnostic ne peut pas rapporter lui-même.
		Sender->SendChatMessage(TEXT("Director de faune INTROUVABLE : il n'est pas enregistre dans le GameWorldModule."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(TEXT("--- diagnostic faune ---"), FLinearColor::Green);
	for (const FString& Line : Fauna->GetDiagnostics())
	{
		const bool bIsCause = Line.Contains(TEXT("CAUSE"));
		Sender->SendChatMessage(Line, bIsCause ? FLinearColor::Red : FLinearColor::White);
	}

	return EExecutionStatus::COMPLETED;
}
