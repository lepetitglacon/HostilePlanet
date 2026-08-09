#include "Fauna/HP_FaunaCommand.h"

#include "Fauna/HP_FaunaDirector.h"

#include "Command/CommandSender.h"
#include "FGPlayerController.h"

AHP_FaunaCommand::AHP_FaunaCommand()
{
	CommandName = TEXT("fauna");
	Usage = FText::FromString(TEXT("/fauna bench <n> [r_m] [noai|nomove|noanim|nocollision|notick|static ...] | kill [rayon_m] | loot clean [rayon_m] | vanilla [on|off] | list | groups [on|off|cull <n>] | window [on|off] | steer [off] | xray [on|off] | on | off | sweep | pop [on|off] | diag"));
	MinNumberOfArguments = 1;
	bOnlyUsableByPlayer = true;
}

EExecutionStatus AHP_FaunaCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	const FString SubCommand = Arguments[0].ToLower();

	if (SubCommand == TEXT("bench"))   return HandleBench(Sender, Arguments);
	if (SubCommand == TEXT("kill"))    return HandleKill(Sender, Arguments);
	if (SubCommand == TEXT("loot"))    return HandleLoot(Sender, Arguments);
	if (SubCommand == TEXT("list"))    return HandleList(Sender);
	if (SubCommand == TEXT("groups"))  return HandleGroups(Sender, Arguments);
	if (SubCommand == TEXT("window"))  return HandleWindow(Sender, Arguments);
	if (SubCommand == TEXT("steer"))   return HandleSteer(Sender, Arguments);
	if (SubCommand == TEXT("on"))      return HandleActive(Sender, true);
	if (SubCommand == TEXT("off"))     return HandleActive(Sender, false);
	if (SubCommand == TEXT("sweep"))   return HandleSweep(Sender);
	if (SubCommand == TEXT("vanilla")) return HandleVanilla(Sender, Arguments);
	if (SubCommand == TEXT("pop"))     return HandlePop(Sender, Arguments);
	if (SubCommand == TEXT("diag"))    return HandleDiag(Sender);
	if (SubCommand == TEXT("nocollide")) return HandleNoCollide(Sender, Arguments);
	if (SubCommand == TEXT("corpses")) return HandleCorpses(Sender, Arguments);
	if (SubCommand == TEXT("directmove")) return HandleDirectMove(Sender, Arguments);
	if (SubCommand == TEXT("budget")) return HandleBudget(Sender, Arguments);
	if (SubCommand == TEXT("anim")) return HandleAnim(Sender, Arguments);
	if (SubCommand == TEXT("xray")) return HandleXRay(Sender, Arguments);

	Sender->SendChatMessage(TEXT("Usage : /fauna bench <n> [r_m] [noai|nomove|noanim|nocollision|notick|static ...] | kill [rayon_m] | loot clean [rayon_m] | vanilla [on|off] | list | groups [on|off|cull <n>] | window [on|off] | steer [off] | nocollide [on|off] | corpses [<s>|off|clean] | xray [on|off] | on | off | sweep | pop [on|off] | diag"), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_FaunaCommand::HandleXRay(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Sans argument : bascule — le contrat qu'attendent les switches du panneau F7.
	const bool bOn = (Arguments.Num() < 2)
		? !Fauna->IsSpawnerXRayEnabled()
		: Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
	Fauna->SetSpawnerXRay(bOn);

	Sender->SendChatMessage(bOn
		? TEXT("X-ray des spawners : ON — mat magenta par groupe resident, visible a travers les murs (grottes comprises).")
		: TEXT("X-ray des spawners : OFF."), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleNoCollide(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Sans argument : l'etat. Le levier se bascule a chaud PENDANT une vague — c'est tout
	// l'interet, on voit la frame changer sous les yeux (#83).
	if (Arguments.Num() < 2)
	{
		int32 Movers = 0; float RadiusCm = 0.f, Density = 0.f;
		Fauna->GetCrowdStats(Movers, RadiusCm, Density);
		Sender->SendChatMessage(FString::Printf(
			TEXT("collision mob<->mob : %s | troupeau %d mobs, rayon %.0f m, densite %.1f /100m2, cadavres %d"),
			Fauna->IsNoInterMobCollision() ? TEXT("COUPEE") : TEXT("active"),
			Movers, RadiusCm / 100.f, Density, Fauna->CountCorpses()), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const bool bOff = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
	Fauna->SetNoInterMobCollision(bOff);

	Sender->SendChatMessage(bOff
		? TEXT("Collision mob<->mob COUPEE : ils se traversent, les tirs les touchent toujours. Regarde les fps.")
		: TEXT("Collision mob<->mob retablie."), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleAnim(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(FString::Printf(TEXT("animation des Visual : %s"),
			Fauna->IsVisualAnimation() ? TEXT("RENDUE") : TEXT("coupee")), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const bool bOn = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
	Fauna->SetVisualAnimation(bOn);

	Sender->SendChatMessage(bOn
		? TEXT("Animation RENDUE aux Visual (a l'ecran seulement). Compare la frame — puis /fauna budget.")
		: TEXT("Animation des Visual coupee."), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleBudget(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// L'ETAT : ce que le budget CROIT payer, ce qu'il paie VRAIMENT, et le plafond qui en decoule.
	// C'est cette confrontation qui a revele le facteur 38 (#83) — elle merite d'etre a une
	// commande de distance, pas d'un depouillement de CSV.
	const auto Report = [&]()
	{
		const float Measured = AHP_FaunaDirector::GetMeasuredVisualCostMs();
		const float Cap = Fauna->VisualCostMs > 0.f ? Fauna->FrameBudgetMs / Fauna->VisualCostMs : 0.f;

		Sender->SendChatMessage(FString::Printf(
			TEXT("budget %.1f ms | visual %.4f ms -> plafond %.0f mobs | vanilla %.3f ms -> %.0f mobs"),
			Fauna->FrameBudgetMs, Fauna->VisualCostMs, Cap,
			Fauna->VanillaCostMs,
			Fauna->VanillaCostMs > 0.f ? Fauna->FrameBudgetMs / Fauna->VanillaCostMs : 0.f),
			FLinearColor::White);

		if (Measured > 0.f)
		{
			const float Ratio = Fauna->VisualCostMs / Measured;
			Sender->SendChatMessage(FString::Printf(
				TEXT("visual MESURE : %.4f ms/mob/frame (le budget est %.1fx %s) -> /fauna budget auto"),
				Measured, Ratio >= 1.f ? Ratio : 1.f / Ratio,
				Ratio >= 1.f ? TEXT("trop prudent") : TEXT("TROP OPTIMISTE")),
				Ratio >= 1.f ? FLinearColor::Yellow : FLinearColor::Red);
		}
		else
		{
			Sender->SendChatMessage(
				TEXT("visual MESURE : rien encore — il faut des mobs Visual en mouvement direct."),
				FLinearColor::Gray);
		}
	};

	if (Arguments.Num() < 2)
	{
		Report();
		return EExecutionStatus::COMPLETED;
	}

	// `auto` : le budget se recale sur SA PROPRE MESURE. C'est la reponse au piege de #83 — une
	// valeur devinee ment tot ou tard, une valeur mesuree se corrige toute seule.
	if (Arguments[1].Equals(TEXT("auto"), ESearchCase::IgnoreCase))
	{
		const float Measured = AHP_FaunaDirector::GetMeasuredVisualCostMs();
		if (Measured <= 0.f)
		{
			Sender->SendChatMessage(
				TEXT("Rien a mesurer : lance une vague avec /fauna directmove on, puis reessaie."),
				FLinearColor::Red);
			return EExecutionStatus::UNCOMPLETED;
		}

		const float Old = Fauna->VisualCostMs;
		Fauna->VisualCostMs = Measured;
		Sender->SendChatMessage(FString::Printf(
			TEXT("visual %.4f -> %.4f ms (mesure). Plafond : %.0f -> %.0f mobs."),
			Old, Measured,
			Old > 0.f ? Fauna->FrameBudgetMs / Old : 0.f, Fauna->FrameBudgetMs / Measured),
			FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// `reset` : les compteurs repartent de zero, pour mesurer une configuration precise.
	if (Arguments[1].Equals(TEXT("reset"), ESearchCase::IgnoreCase))
	{
		AHP_FaunaDirector::ResetPerfCounters();
		Sender->SendChatMessage(TEXT("Compteurs de perf remis a zero."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// /fauna budget visual <ms> | vanilla <ms>
	if (Arguments.Num() >= 3)
	{
		const float Value = FCString::Atof(*Arguments[2]);
		if (Value <= 0.f)
		{
			Sender->SendChatMessage(TEXT("Valeur attendue > 0."), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		if (Arguments[1].Equals(TEXT("visual"), ESearchCase::IgnoreCase))
		{
			Fauna->VisualCostMs = Value;
		}
		else if (Arguments[1].Equals(TEXT("vanilla"), ESearchCase::IgnoreCase))
		{
			Fauna->VanillaCostMs = Value;
		}
		else
		{
			Sender->SendChatMessage(TEXT("Usage : /fauna budget [<ms> | visual <ms> | vanilla <ms> | auto | reset]"), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
		Report();
		return EExecutionStatus::COMPLETED;
	}

	// /fauna budget <ms> -> l'enveloppe elle-meme.
	const float Budget = FCString::Atof(*Arguments[1]);
	if (Budget <= 0.f)
	{
		Sender->SendChatMessage(TEXT("Usage : /fauna budget [<ms> | visual <ms> | vanilla <ms> | auto | reset]"), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	Fauna->FrameBudgetMs = Budget;
	Report();
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleDirectMove(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		int32 Movers = 0; float RadiusCm = 0.f, Density = 0.f;
		Fauna->GetCrowdStats(Movers, RadiusCm, Density);
		Sender->SendChatMessage(FString::Printf(
			TEXT("mouvement direct : %s | %d mobs pilotes, rayon %.0f m"),
			Fauna->IsDirectVisualMovement() ? TEXT("ACTIF") : TEXT("rendu au CharacterMovement"),
			Movers, RadiusCm / 100.f), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const bool bOn = Arguments[1].Equals(TEXT("on"), ESearchCase::IgnoreCase);
	Fauna->SetDirectVisualMovement(bOn);

	Sender->SendChatMessage(bOn
		? TEXT("Mouvement direct ACTIF : les Visual sont poses par le director, sans CharacterMovement.")
		: TEXT("Mouvement rendu au CharacterMovement (comportement d'origine)."), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleCorpses(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() < 2)
	{
		Sender->SendChatMessage(FString::Printf(
			TEXT("cadavres charges : %d | duree de vie : %s"),
			Fauna->CountCorpses(),
			Fauna->CorpseLifetimeS > 0.f
				? *FString::Printf(TEXT("%.0f s"), Fauna->CorpseLifetimeS)
				: TEXT("celle du jeu")), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	// `clean` : tout de suite, sans attendre. Le geste qui mesure ce que coutent les cadavres —
	// on l'appelle en plein combat et on lit l'ecart de frame.
	if (Arguments[1].Equals(TEXT("clean"), ESearchCase::IgnoreCase))
	{
		const int32 Cleared = Fauna->ClearCorpses();
		Sender->SendChatMessage(FString::Printf(TEXT("%d cadavre(s) efface(s)."), Cleared), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	if (Arguments[1].Equals(TEXT("off"), ESearchCase::IgnoreCase))
	{
		Fauna->CorpseLifetimeS = 0.f;
		Sender->SendChatMessage(TEXT("Nettoyage des cadavres rendu au jeu."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const float Seconds = FCString::Atof(*Arguments[1]);
	if (Seconds <= 0.f)
	{
		Sender->SendChatMessage(TEXT("Usage : /fauna corpses <secondes> | off | clean"), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	Fauna->CorpseLifetimeS = Seconds;
	Sender->SendChatMessage(FString::Printf(
		TEXT("Les cadavres partent %.0f s apres leur mort (balayage 1 Hz)."), Seconds), FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleGroups(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// `/fauna groups` sans argument : l'etat, c'est la reponse par defaut.
	if (Arguments.Num() < 2)
	{
		for (const FString& Line : Fauna->GetGroupReport())
		{
			Sender->SendChatMessage(Line, FLinearColor::White);
		}
		return EExecutionStatus::COMPLETED;
	}

	const FString Action = Arguments[1].ToLower();

	if (Action == TEXT("on") || Action == TEXT("off"))
	{
		const bool bOn = (Action == TEXT("on"));

		// Le message part AVANT l'action, comme pour /fauna on : si le peuplement plante, le chat
		// aura montre qu'on en est la.
		Sender->SendChatMessage(
			bOn ? TEXT("Activation du peuplement numerique...") : TEXT("Extinction du peuplement..."),
			FLinearColor::Yellow);

		Fauna->SetPopulateGroups(bOn);

		if (bOn)
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Peuplement ACTIF : %d groupes, %d mobs numeriques. Les groupes suivent les balayages (%s)."),
				Fauna->GetGroupCount(), Fauna->GetTotalMobCount(),
				Fauna->IsActive() ? TEXT("inventaire actif") : TEXT("inventaire ETEINT : /fauna on pour en decouvrir d'autres")),
				FLinearColor::Green);
		}
		else
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Peuplement ETEINT. Les %d groupes existants restent en memoire et en sauvegarde."),
				Fauna->GetGroupCount()), FLinearColor::Green);
		}
		return EExecutionStatus::COMPLETED;
	}

	if (Action == TEXT("cull"))
	{
		const int32 Wanted = (Arguments.Num() >= 3) ? FCString::Atoi(*Arguments[2]) : 0;
		if (Wanted <= 0)
		{
			Sender->SendChatMessage(TEXT("Usage : /fauna groups cull <n>  (n > 0)"), FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		const int32 Removed = Fauna->CullMobs(Wanted);
		Sender->SendChatMessage(FString::Printf(
			TEXT("%d mobs retires (%d demandes). Restants : %d — la repopulation se lit sur /fauna list."),
			Removed, Wanted, Fauna->GetTotalMobCount()),
			Removed > 0 ? FLinearColor::Green : FLinearColor::Yellow);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(TEXT("Usage : /fauna groups [on|off|cull <n>]"), FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}

EExecutionStatus AHP_FaunaCommand::HandleWindow(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Sans argument : l'etat et les formes — c'est la ligne qu'on lit en boucle pendant les tests.
	if (Arguments.Num() < 2)
	{
		int32 NumNumeric = 0, NumVisual = 0, NumInstantiated = 0, NumVanilla = 0;
		Fauna->GetFormCounts(NumNumeric, NumVisual, NumInstantiated, NumVanilla);
		Sender->SendChatMessage(FString::Printf(
			TEXT("Fenetre : %s — %d numeriques, %d visuels, %d vanilla — cout estime %.2f/%.1f ms — %d detruits par le jeu."),
			Fauna->IsWindowEnabled() ? TEXT("ACTIVE") : TEXT("ETEINTE (/fauna window on)"),
			NumNumeric, NumVisual, NumVanilla,
			Fauna->GetEstimatedCostMs(), Fauna->FrameBudgetMs,
			Fauna->GetExternallyDestroyedCount()), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const FString Action = Arguments[1].ToLower();
	if (Action != TEXT("on") && Action != TEXT("off"))
	{
		Sender->SendChatMessage(TEXT("Usage : /fauna window [on|off]"), FLinearColor::Yellow);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	const bool bOn = (Action == TEXT("on"));
	Sender->SendChatMessage(
		bOn ? TEXT("Activation de la fenetre d'instanciation...") : TEXT("Extinction : re-absorption de tous les mobs..."),
		FLinearColor::Yellow);

	Fauna->SetWindowEnabled(bOn);

	if (bOn && !Fauna->IsPopulatingGroups())
	{
		Sender->SendChatMessage(TEXT("Attention : peuplement ETEINT — sans groupes, la fenetre n'a personne a promouvoir (/fauna groups on)."),
			FLinearColor::Yellow);
	}
	Sender->SendChatMessage(bOn
		? TEXT("Fenetre ACTIVE : approche-toi d'un nid, ses creatures doivent apparaitre AVANT que tu les voies.")
		: TEXT("Fenetre ETEINTE : tout est redevenu numerique."), FLinearColor::Green);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_FaunaCommand::HandleSteer(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	if (Arguments.Num() >= 2 && Arguments[1].ToLower() == TEXT("off"))
	{
		Fauna->StopSteerTest();
		Sender->SendChatMessage(TEXT("Pilotage arrete : les creatures decelerent toutes seules."), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	const AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Commande joueur uniquement (il faut une position)."), FLinearColor::Red);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	const int32 Enrolled = Fauna->GetSteerTestCreatureCount();
	if (Enrolled == 0)
	{
		Sender->SendChatMessage(TEXT("Aucune creature enrolee : fais d'abord /fauna bench <n> <rayon> noai."), FLinearColor::Yellow);
		return EExecutionStatus::UNCOMPLETED;
	}

	Fauna->SetSteerTest(PlayerController->GetPawnLocation());
	Sender->SendChatMessage(FString::Printf(
		TEXT("%d creatures sans controller pilotees vers TOI, en boids. /fauna steer off pour arreter."), Enrolled),
		FLinearColor::Green);
	return EExecutionStatus::COMPLETED;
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

EExecutionStatus AHP_FaunaCommand::HandleBench(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	const AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Borne haute a 10000 et non 1000 : la forme « horde » (sans anim ni IA) tient 3000 creatures a
	// 35 fps, donc un plafond a 1000 ECRETAIT SILENCIEUSEMENT la mesure — on tapait 3000, on en
	// obtenait 1000, et le chiffre rond passait pour un resultat. Le spawn d'un gros lot fige la
	// frame une seconde ou deux : c'est le prix d'un cheat, pas un probleme.
	const int32 Count = (Arguments.Num() >= 2)
		? FMath::Clamp(FCString::Atoi(*Arguments[1]), 1, 10000)
		: 50;

	const float RadiusCm = (Arguments.Num() >= 3)
		? FMath::Max(2.f, FCString::Atof(*Arguments[2])) * 100.f
		: 2000.f;

	// LES RETRAITS SE COMBINENT : tous les arguments a partir du 4e sont cumules. C'est ce qui
	// permet « garde le navmesh, retire les animations » (/fauna bench 1000 30 noanim), la seule
	// configuration qui reponde a la question de gameplay — et qu'une echelle par paliers, elle,
	// ne peut pas exprimer.
	EHP_BenchStrip Strip = EHP_BenchStrip::None;
	TArray<FString> StripLabels;
	for (int32 i = 3; i < Arguments.Num(); ++i)
	{
		const FString Asked = Arguments[i].ToLower();
		if (Asked == TEXT("noai"))            { Strip |= EHP_BenchStrip::NoAI;        StripLabels.Add(TEXT("IA+navmesh")); }
		else if (Asked == TEXT("nomove"))     { Strip |= EHP_BenchStrip::NoMove;      StripLabels.Add(TEXT("deplacement")); }
		else if (Asked == TEXT("noanim"))     { Strip |= EHP_BenchStrip::NoAnim;      StripLabels.Add(TEXT("animation")); }
		else if (Asked == TEXT("nocollision")){ Strip |= EHP_BenchStrip::NoCollision; StripLabels.Add(TEXT("collision")); }
		else if (Asked == TEXT("notick"))     { Strip |= EHP_BenchStrip::NoTick;      StripLabels.Add(TEXT("tick")); }
		else if (Asked == TEXT("static"))
		{
			// Raccourci : tout retirer d'un coup, au plus pres d'une silhouette purement visuelle.
			Strip |= EHP_BenchStrip::NoAI | EHP_BenchStrip::NoMove | EHP_BenchStrip::NoAnim
				| EHP_BenchStrip::NoCollision | EHP_BenchStrip::NoTick;
			StripLabels.Add(TEXT("tout (silhouette)"));
		}
		else if (Asked != TEXT("full"))
		{
			Sender->SendChatMessage(
				TEXT("Retraits (combinables) : noai | nomove | noanim | nocollision | notick | static | full"),
				FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}
	}

	const FString StripLabel = StripLabels.Num() > 0
		? FString::Join(StripLabels, TEXT(" + "))
		: FString(TEXT("rien (creature vanilla complete)"));

	const int32 Before = Fauna->CountHostileCreatures();
	const int32 Spawned = Fauna->SpawnBenchmarkCreatures(PlayerController->GetPawnLocation(), Count, RadiusCm, Strip);

	Sender->SendChatMessage(
		FString::Printf(TEXT("%d/%d creatures spawnees, retire : %s (il y en avait %d avant)."),
			Spawned, Count, *StripLabel, Before),
		Spawned > 0 ? FLinearColor::Green : FLinearColor::Red);

	// UN EFFECTIF AMPUTE EN SILENCE REND TOUTE LA MESURE FAUSSE : on croit compter 300 creatures,
	// il y en a 40, et les fps releves ne veulent plus rien dire. On dit donc POURQUOI.
	if (Spawned < Count)
	{
		Sender->SendChatMessage(
			FString::Printf(TEXT("  Manque %d : %d sans sol (cellule non chargee), %d refusees par le jeu."),
				Count - Spawned, Fauna->GetLastBenchNoGround(), Fauna->GetLastBenchRefused()),
			FLinearColor::Red);

		if (Fauna->GetLastBenchNoGround() > 0)
		{
			Sender->SendChatMessage(
				TEXT("  -> rayon trop grand pour ici : reduis-le, ou va dans une zone plus ouverte et deja exploree."),
				FLinearColor::Yellow);
		}
	}

	// LE PROTOCOLE EST DANS LA COMMANDE, pas dans un document qu'on relira jamais au bon moment.
	Sender->SendChatMessage(TEXT("  /hud on affiche les mobs et les fps en direct : plus besoin de la console pour comparer."), FLinearColor::White);
	Sender->SendChatMessage(TEXT("  Les retraits se COMBINENT : 'noanim' seul garde l'IA et le navmesh (mille mobs qui marchent sans animer)."), FLinearColor::White);
	Sender->SendChatMessage(TEXT("  /fauna kill, puis meme effectif avec un retrait de plus : l'ECART = le cout de ce qu'on vient d'enlever."), FLinearColor::White);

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

EExecutionStatus AHP_FaunaCommand::HandleLoot(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	// `loot` est un espace de noms : `clean` est le seul verbe aujourd'hui, la place est gardée
	// pour un futur `loot restore` sans changer la syntaxe.
	if (Arguments.Num() < 2 || Arguments[1].ToLower() != TEXT("clean"))
	{
		Sender->SendChatMessage(TEXT("Usage : /fauna loot clean [rayon_m]"), FLinearColor::Yellow);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);
	if (!Fauna)
	{
		Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Rayon optionnel, même convention que /fauna kill : en mètres, autour du joueur.
	FVector Center = FVector::ZeroVector;
	float RadiusCm = 0.f; // 0 = pas de limite
	if (Arguments.Num() >= 3)
	{
		const float Meters = FCString::Atof(*Arguments[2]);
		if (Meters > 0.f)
		{
			RadiusCm = Meters * 100.f;
			if (const AFGPlayerController* PlayerController = Sender->GetPlayer())
			{
				Center = PlayerController->GetPawnLocation();
			}
		}
	}

	const AHP_FaunaDirector::FLootCleanReport Report = Fauna->CleanCreatureLoot(Center, RadiusCm);

	// LE SOL EN PREMIER : c'est ce qu'on voit à l'écran, donc c'est ce que la commande annonce.
	Sender->SendChatMessage(
		FString::Printf(TEXT("%d butin(s) au sol detruit(s)%s."),
			Report.Pickups,
			RadiusCm > 0.f ? *FString::Printf(TEXT(" dans %.0f m"), RadiusCm / 100.f) : TEXT(" (toute la zone chargee)")),
		Report.Pickups > 0 ? FLinearColor::Green : FLinearColor::Yellow);

	if (!Report.bPropertyFound)
	{
		Sender->SendChatMessage(
			TEXT("  mItemToDrop introuvable sur AFGCreature (le jeu a change ?) : les PROCHAINS drops ne sont pas coupes."),
			FLinearColor::Red);
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		FString::Printf(TEXT("  et pour la suite : %d espece(s) neutralisee(s), %d creature(s) chargee(s) videe(s), %d butin(s) attache(s) detruit(s)."),
			Report.Species, Report.Stripped, Report.Attached),
		FLinearColor(0.6f, 0.6f, 0.6f));

	// LE DÉTAIL, MÊME QUAND TOUT VA BIEN — « 0 » a plusieurs causes (rien de chargé, tout passif,
	// déjà nettoyé, hors rayon) indiscernables sans les compteurs, exactement comme pour le kill.
	Sender->SendChatMessage(
		FString::Printf(TEXT("  creatures vues %d | passives epargnees %d | butins hors rayon %d — un redemarrage du jeu restaure les drops."),
			Report.Seen, Report.Passive, Report.PickupsOutOfRange),
		FLinearColor(0.6f, 0.6f, 0.6f));

	// L'avertissement de la seule vraie casse possible : le balayage ne distingue pas une carcasse
	// d'un objet qu'ON a lâché — les deux sont nés en cours de jeu. Prévenir coûte une ligne.
	Sender->SendChatMessage(
		TEXT("  Attention : detruit AUSSI les objets laches au sol par le joueur (pas ceux places par la carte)."),
		FLinearColor::Yellow);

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
