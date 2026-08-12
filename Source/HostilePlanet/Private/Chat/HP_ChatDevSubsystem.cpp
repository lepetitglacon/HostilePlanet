#include "Chat/HP_ChatDevSubsystem.h"

#include "Chat/HP_ChatInputProcessor.h"
#include "Chat/HP_CommandPopup.h"

#include "FGPlayerController.h"
#include "Command/ChatCommandLibrary.h"
#include "Command/ChatCommandInstance.h"

#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPChatDev, Log, All);

UHP_ChatDevSubsystem* UHP_ChatDevSubsystem::Get(const UObject* WorldContext)
{
	if (!WorldContext)
	{
		return nullptr;
	}
	if (const UWorld* World = WorldContext->GetWorld())
	{
		if (UGameInstance* GI = World->GetGameInstance())
		{
			return GI->GetSubsystem<UHP_ChatDevSubsystem>();
		}
	}
	return nullptr;
}

void UHP_ChatDevSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	// On se branche sur chaque PlayerController local qui démarre : c'est là qu'on hooke son
	// delegate "message entré" (pour l'historique) et qu'on enregistre le capteur clavier Slate.
	PCBegunPlayHandle = AFGPlayerController::PlayerControllerBegunPlay.AddUObject(
		this, &UHP_ChatDevSubsystem::OnPlayerControllerBegunPlay);
}

void UHP_ChatDevSubsystem::Deinitialize()
{
	if (PCBegunPlayHandle.IsValid())
	{
		AFGPlayerController::PlayerControllerBegunPlay.Remove(PCBegunPlayHandle);
		PCBegunPlayHandle.Reset();
	}

	if (bProcessorRegistered && InputProcessor.IsValid() && FSlateApplication::IsInitialized())
	{
		FSlateApplication::Get().UnregisterInputPreProcessor(InputProcessor);
	}
	InputProcessor.Reset();
	bProcessorRegistered = false;

	FHP_CommandPopup::Hide();

	Super::Deinitialize();
}

void UHP_ChatDevSubsystem::OnPlayerControllerBegunPlay(AFGPlayerController* PC)
{
	if (!PC || !PC->IsLocalController())
	{
		return; // outil client : on ignore les PC distants / serveur dédié
	}

	LocalPC = PC;

	// Historique : on enregistre chaque message que CE joueur envoie, avant traitement.
	PC->ChatMessageEntered.AddUObject(this, &UHP_ChatDevSubsystem::OnChatMessageEntered);

	// Capteur clavier : une seule fois, quand Slate est prêt (garanti ici, on est en jeu client).
	EnsureInputProcessorRegistered();
}

void UHP_ChatDevSubsystem::EnsureInputProcessorRegistered()
{
	if (bProcessorRegistered || !FSlateApplication::IsInitialized())
	{
		return;
	}

	InputProcessor = MakeShared<FHP_ChatInputProcessor>(this);
	FSlateApplication::Get().RegisterInputPreProcessor(InputProcessor);
	bProcessorRegistered = true;

	UE_LOG(LogHPChatDev, Log, TEXT("[HP] Chat dev tool actif (historique Haut/Bas + autocomplétion Tab)."));
}

void UHP_ChatDevSubsystem::OnChatMessageEntered(const FString& Message, bool& bShouldSend)
{
	// On n'annule jamais l'envoi : on ne fait qu'observer pour construire l'historique.
	RecordSentMessage(Message);
}

// ---------------------------------------------------------------------------------------------
// Historique
// ---------------------------------------------------------------------------------------------

void UHP_ChatDevSubsystem::RecordSentMessage(const FString& Message)
{
	const FString Trimmed = Message.TrimStartAndEnd();
	if (Trimmed.IsEmpty())
	{
		return;
	}

	// Évite d'empiler deux fois la même commande consécutive (comme un shell).
	if (History.Num() > 0 && History.Last().Equals(Trimmed, ESearchCase::CaseSensitive))
	{
		ResetNavigation();
		return;
	}

	History.Add(Trimmed);
	if (History.Num() > MaxHistory)
	{
		History.RemoveAt(0, History.Num() - MaxHistory);
	}
	ResetNavigation();
}

void UHP_ChatDevSubsystem::ClearHistory()
{
	History.Reset();
	ResetNavigation();
}

void UHP_ChatDevSubsystem::ResetNavigation()
{
	NavIndex = INDEX_NONE;
	PendingText.Reset();
}

bool UHP_ChatDevSubsystem::NavigateOlder(const FString& CurrentText, FString& OutText)
{
	if (History.Num() == 0)
	{
		return false;
	}

	if (NavIndex == INDEX_NONE)
	{
		// Premier appui sur Haut : on mémorise ce que le joueur tapait, et on part du plus récent.
		PendingText = CurrentText;
		NavIndex = History.Num() - 1;
	}
	else if (NavIndex > 0)
	{
		--NavIndex;
	}
	// Sinon on est déjà au plus ancien : on y reste.

	OutText = History[NavIndex];
	return true;
}

bool UHP_ChatDevSubsystem::NavigateNewer(const FString& CurrentText, FString& OutText)
{
	if (NavIndex == INDEX_NONE)
	{
		return false; // pas en navigation : Bas ne fait rien
	}

	if (NavIndex < History.Num() - 1)
	{
		++NavIndex;
		OutText = History[NavIndex];
		return true;
	}

	// On était sur le plus récent : un cran de plus = retour au texte en cours de frappe.
	OutText = PendingText;
	ResetNavigation();
	return true;
}

// ---------------------------------------------------------------------------------------------
// Popup d'autocomplétion — extraction des sous-commandes depuis les chaînes Usage
// ---------------------------------------------------------------------------------------------

namespace
{
	/**
	 * Le popup ne liste pas que les commandes de base : il déplie les SOUS-COMMANDES littérales
	 * ("/repair" -> "/repair cheat" -> "/repair cheat all"). Personne ne les déclare : on les lit
	 * dans la chaîne `Usage` que chaque commande écrit déjà, avec ses conventions constatées :
	 *
	 *     /repair cheat [all] - gratuit | /repair cost - le prix      (variantes séparées par |)
	 *     /threat get|set <n>|add <n>|here|grid - ...                 (alternatives collées)
	 *     /turret targeting [set <cle> <v>] | bench ramp <T>         (segments sans "/nom" = enfants)
	 *
	 *  - `<...>`  = une VALEUR : le chemin s'arrête là.
	 *  - `[...]`  = groupe optionnel : chemin émis avec ET sans les mots-clés qu'il contient.
	 *  - ` - `    = la description de la variante (affichée dans la colonne de droite).
	 *
	 * Reste l'ambiguïté [all] (mot-clé à taper tel quel) contre [n] (une valeur) : rien ne les
	 * distingue syntaxiquement. Un mot est traité en VALEUR s'il contient autre chose que des
	 * lettres, ou s'il figure dans la courte liste ci-dessous — les noms de paramètres qu'on
	 * utilise réellement dans nos Usage. C'est le seul endroit à enrichir si un faux candidat
	 * apparaît dans le popup.
	 */
	bool HPChat_IsValueWord(const FString& Word)
	{
		if (Word.IsEmpty())
		{
			return true;
		}
		for (const TCHAR C : Word)
		{
			if (!FChar::IsAlpha(C))
			{
				return true; // chiffres, underscores, chevrons résiduels : jamais un mot-clé
			}
		}
		static const TCHAR* ValueWords[] = {
			TEXT("n"), TEXT("v"), TEXT("s"), TEXT("f"), TEXT("m"), TEXT("t"),
			TEXT("type"), TEXT("nombre"), TEXT("section"), TEXT("replique"),
			TEXT("cle"), TEXT("vague"), TEXT("phase"), TEXT("min"), TEXT("max"),
		};
		for (const TCHAR* ValueWord : ValueWords)
		{
			if (Word.Equals(ValueWord, ESearchCase::IgnoreCase))
			{
				return true;
			}
		}
		return false;
	}

	/** Découpe sur les '|' hors crochets/chevrons. */
	void HPChat_SplitTopLevel(const FString& In, TArray<FString>& Out)
	{
		FString Current;
		int32 Depth = 0;
		for (const TCHAR C : In)
		{
			if (C == TEXT('[') || C == TEXT('<'))
			{
				++Depth;
			}
			else if (C == TEXT(']') || C == TEXT('>'))
			{
				Depth = FMath::Max(0, Depth - 1);
			}
			if (C == TEXT('|') && Depth == 0)
			{
				Out.Add(MoveTemp(Current));
				Current.Reset();
			}
			else
			{
				Current.AppendChar(C);
			}
		}
		Out.Add(MoveTemp(Current));
	}

	/** Tokenise une variante : mots nus, groupes `<...>` et `[...]` (ces derniers peuvent contenir des espaces). */
	void HPChat_Tokenize(const FString& In, TArray<FString>& Out)
	{
		const int32 Len = In.Len();
		int32 i = 0;
		while (i < Len)
		{
			while (i < Len && FChar::IsWhitespace(In[i]))
			{
				++i;
			}
			if (i >= Len)
			{
				break;
			}
			int32 Start = i;
			if (In[i] == TEXT('[') || In[i] == TEXT('<'))
			{
				const TCHAR Close = (In[i] == TEXT('[')) ? TEXT(']') : TEXT('>');
				while (i < Len && In[i] != Close)
				{
					++i;
				}
				++i; // inclut la fermeture (ou dépasse proprement si elle manque)
			}
			else
			{
				while (i < Len && !FChar::IsWhitespace(In[i]))
				{
					++i;
				}
			}
			Out.Add(In.Mid(Start, i - Start));
		}
	}

	/**
	 * Les mots-clés de tête d'une alternative de groupe optionnel ("set <cle> <v>" -> "set").
	 * Vide si l'alternative commence par une valeur ("<section> on" -> rien à proposer).
	 */
	FString HPChat_LeadingKeywords(const FString& Alternative)
	{
		TArray<FString> Words;
		Alternative.TrimStartAndEnd().ParseIntoArray(Words, TEXT(" "));
		FString Path;
		for (const FString& Word : Words)
		{
			if (Word.StartsWith(TEXT("<")) || Word.StartsWith(TEXT("[")) || HPChat_IsValueWord(Word))
			{
				break;
			}
			Path += (Path.IsEmpty() ? TEXT("") : TEXT(" "));
			Path += Word;
		}
		return Path;
	}

	/**
	 * Déplie une variante ("cheat [all] - gratuit") en chemins littéraux relatifs, chacun avec la
	 * signature qui reste à taper après lui :
	 *
	 *     "cheat [all]"        ->  ("cheat", "[all]")  puis  ("cheat all", "")
	 *     "<type> [nombre]"    ->  ("", "<type> [nombre]")       (le chemin vide = la base)
	 *     "set <cle> <v>"      ->  ("set", "<cle> <v>")
	 *
	 * Le chemin est ce que Tab insère ; la signature n'est qu'affichée.
	 */
	void HPChat_ExpandVariant(const FString& Variant, TArray<TPair<FString, FString>>& OutPaths)
	{
		TArray<FString> Tokens;
		HPChat_Tokenize(Variant, Tokens);

		auto TailFrom = [&Tokens](int32 From)
		{
			FString Tail;
			for (int32 i = From; i < Tokens.Num(); ++i)
			{
				Tail += (Tail.IsEmpty() ? TEXT("") : TEXT(" "));
				Tail += Tokens[i];
			}
			return Tail;
		};

		FString Path;
		for (int32 Index = 0; Index < Tokens.Num(); ++Index)
		{
			const FString& Token = Tokens[Index];
			if (Token.StartsWith(TEXT("<")))
			{
				// Une valeur : le chemin s'arrête là, la valeur (et la suite) devient sa signature.
				OutPaths.Emplace(Path, TailFrom(Index));
				return;
			}
			if (Token.StartsWith(TEXT("[")))
			{
				// Groupe optionnel : le chemin SANS le groupe, dont la signature MONTRE le groupe,
				// plus une branche par mot-clé qu'il propose. On s'arrête là (un groupe optionnel
				// est toujours en fin de forme dans nos Usage — pas de combinatoire au-delà).
				OutPaths.Emplace(Path, TailFrom(Index));
				FString Inner = Token.Mid(1, Token.Len() - (Token.EndsWith(TEXT("]")) ? 2 : 1));
				TArray<FString> Alternatives;
				HPChat_SplitTopLevel(Inner, Alternatives);
				for (const FString& Alternative : Alternatives)
				{
					const FString Keywords = HPChat_LeadingKeywords(Alternative);
					if (!Keywords.IsEmpty())
					{
						OutPaths.Emplace(Path.IsEmpty() ? Keywords : Path + TEXT(" ") + Keywords,
							TailFrom(Index + 1));
					}
				}
				return;
			}
			if (HPChat_IsValueWord(Token))
			{
				OutPaths.Emplace(Path, TailFrom(Index));
				return;
			}
			Path += (Path.IsEmpty() ? TEXT("") : TEXT(" "));
			Path += Token;
			// Chaque étage du chemin est un candidat ("cheat", puis "cheat all"), avec ce qui
			// resterait à taper derrière lui comme signature.
			OutPaths.Emplace(Path, TailFrom(Index + 1));
		}
	}
}

void UHP_ChatDevSubsystem::GatherCommandCandidates(const FString& Token, TArray<FHP_ChatCommandCandidate>& Out) const
{
	AChatCommandSubsystem* Commands = AChatCommandSubsystem::Get(LocalPC.Get());
	if (!Commands)
	{
		return;
	}

	for (AChatCommandInstance* Cmd : Commands->GetRegisteredCommands())
	{
		if (!Cmd)
		{
			continue;
		}

		const FString Usage = Cmd->Usage.ToString();

		// Variantes de l'Usage. Un segment qui commence par "/xxx" repart de la commande de base ;
		// un segment nu ("list", "bench ramp <T>") est un enfant direct de la base.
		TArray<FString> Segments;
		HPChat_SplitTopLevel(Usage, Segments);

		// chemin relatif -> (signature restante, description de la variante qui l'a produit)
		struct FParsedPath
		{
			FString Path;
			FString Args;
			FString Description;
		};
		TArray<FParsedPath> Paths;
		FString BaseDescription;

		Paths.Add({ FString(), FString(), FString() }); // la commande de base, toujours proposée

		for (FString Segment : Segments)
		{
			Segment.TrimStartAndEndInline();

			// La description : ce qui suit le premier " - ".
			FString Form = Segment;
			FString Description;
			int32 DashIndex = Segment.Find(TEXT(" - "));
			if (DashIndex != INDEX_NONE)
			{
				Form = Segment.Left(DashIndex);
				Description = Segment.Mid(DashIndex + 3).TrimStartAndEnd();
			}
			if (BaseDescription.IsEmpty())
			{
				BaseDescription = Description;
			}

			// Retire le "/nom" de tête s'il est là.
			if (Form.StartsWith(TEXT("/")))
			{
				int32 SpaceIndex;
				Form = Form.FindChar(TEXT(' '), SpaceIndex) ? Form.Mid(SpaceIndex + 1) : FString();
			}

			TArray<TPair<FString, FString>> RelativePaths; // chemin -> signature restante
			HPChat_ExpandVariant(Form, RelativePaths);
			for (const TPair<FString, FString>& Relative : RelativePaths)
			{
				FParsedPath* Known = Paths.FindByPredicate([&Relative](const FParsedPath& P)
				{
					return P.Path == Relative.Key;
				});
				if (!Known)
				{
					Paths.Add({ Relative.Key, Relative.Value, Description });
				}
				else if (Known->Args.IsEmpty() && Known->Description.IsEmpty())
				{
					// L'entrée de base pré-créée : la première variante qui la décrit la complète
					// ("/spawn <type> [nombre]" donne sa signature à "/spawn").
					Known->Args = Relative.Value;
					Known->Description = Description;
				}
			}
		}

		// Un candidat par chemin, sous le nom canonique ET sous chaque alias ("/h cheat" doit
		// marcher si "h" est un alias de repair) — les alias restent rares, ça n'explose pas.
		auto Emit = [&](const FString& Root)
		{
			if (Root.IsEmpty())
			{
				return;
			}
			for (const FParsedPath& Path : Paths)
			{
				FHP_ChatCommandCandidate Candidate;
				Candidate.Name = Path.Path.IsEmpty() ? Root : Root + TEXT(" ") + Path.Path;
				Candidate.Args = Path.Args;
				Candidate.Usage = Path.Description.IsEmpty() ? BaseDescription : Path.Description;
				if (Candidate.Name.StartsWith(Token, ESearchCase::IgnoreCase))
				{
					Out.AddUnique(Candidate); // l'égalité ne porte que sur le nom (cf. operator==)
				}
			}
		};
		Emit(Cmd->CommandName);
		for (const FString& Alias : Cmd->Aliases)
		{
			Emit(Alias);
		}
	}

	Out.Sort([](const FHP_ChatCommandCandidate& A, const FHP_ChatCommandCandidate& B)
	{
		return A.Name < B.Name;
	});
}

void UHP_ChatDevSubsystem::TickCommandPopup(bool bChatInputFocused, const FString& CurrentText, const FVector2D& InputTopLeftAbs)
{
	// Le popup n'a de sens que pendant la frappe d'une commande : chat au focus, texte "/...".
	// Les espaces ne le ferment PAS (les sous-commandes en contiennent : "/repair cheat all") ;
	// il se ferme tout seul dès que plus aucun chemin connu ne matche — donc en pratique quand on
	// attaque les valeurs libres ("/spawn hog 5").
	if (!bChatInputFocused || !CurrentText.StartsWith(TEXT("/")))
	{
		CloseCommandPopup();
		return;
	}
	const FString Token = CurrentText.RightChop(1);

	// Fermé par Échap : il le reste tant que le texte n'a pas changé.
	if (bPopupDismissed)
	{
		if (Token == PopupDismissedToken)
		{
			return;
		}
		bPopupDismissed = false;
	}

	if (!bPopupOpen || Token != PopupToken)
	{
		// La sélection SUIT la commande surlignée quand la liste se refiltre : si "hist" était
		// surligné et qu'il matche toujours, il reste surligné — pas de saut visuel en tapant.
		FString PreviousSelected;
		if (bPopupOpen && PopupEntries.IsValidIndex(PopupSelected))
		{
			PreviousSelected = PopupEntries[PopupSelected].Name;
		}

		PopupEntries.Reset();
		GatherCommandCandidates(Token, PopupEntries);
		if (PopupEntries.Num() == 0)
		{
			CloseCommandPopup();
			return;
		}

		PopupToken = Token;
		PopupSelected = 0;
		if (!PreviousSelected.IsEmpty())
		{
			const int32 Found = PopupEntries.IndexOfByPredicate([&PreviousSelected](const FHP_ChatCommandCandidate& C)
			{
				return C.Name == PreviousSelected;
			});
			if (Found != INDEX_NONE)
			{
				PopupSelected = Found;
			}
		}
		bPopupOpen = true;
	}

	FHP_CommandPopup::Show(PopupEntries, PopupSelected, InputTopLeftAbs);
}

void UHP_ChatDevSubsystem::MoveCommandPopupSelection(int32 Delta)
{
	if (!bPopupOpen || PopupEntries.Num() == 0)
	{
		return;
	}
	PopupSelected = (PopupSelected + Delta + PopupEntries.Num()) % PopupEntries.Num();
	// Pas de Show() ici : le Tick du processor rafraîchit le popup à la frame suivante.
}

bool UHP_ChatDevSubsystem::GetCommandPopupSelected(FString& OutName) const
{
	if (!bPopupOpen || !PopupEntries.IsValidIndex(PopupSelected))
	{
		return false;
	}
	OutName = PopupEntries[PopupSelected].Name;
	return true;
}

void UHP_ChatDevSubsystem::DismissCommandPopup()
{
	if (!bPopupOpen)
	{
		return;
	}
	PopupDismissedToken = PopupToken;
	CloseCommandPopup();
	bPopupDismissed = true; // APRÈS CloseCommandPopup, qui remet le drapeau à zéro
}

void UHP_ChatDevSubsystem::ReopenCommandPopup()
{
	// Il suffit d'oublier le renvoi d'Échap : le prochain Tick rouvrira le popup sur le texte courant.
	bPopupDismissed = false;
}

void UHP_ChatDevSubsystem::CloseCommandPopup()
{
	bPopupOpen = false;
	bPopupDismissed = false;
	PopupToken.Reset();
	PopupEntries.Reset();
	PopupSelected = 0;
	FHP_CommandPopup::Hide();
}
