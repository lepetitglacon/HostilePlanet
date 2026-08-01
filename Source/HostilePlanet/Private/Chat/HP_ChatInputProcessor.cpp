#include "Chat/HP_ChatInputProcessor.h"

#include "Chat/HP_ChatDevSubsystem.h"

#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Text/SMultiLineEditableText.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPChatInput, Log, All);

FHP_ChatInputProcessor::FHP_ChatInputProcessor(UHP_ChatDevSubsystem* InOwner)
	: Owner(InOwner)
{
}

bool FHP_ChatInputProcessor::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// [DIAG TEMPORAIRE 2] logge TOUTES les touches vues par le capteur, pour vérifier si Tab
	// atteint le preprocessor. À retirer une fois le comportement de Tab compris.
	UE_LOG(LogHPChatInput, Warning, TEXT("[HP][DIAG-ALL] key=%s"), *Key.ToString());

	if (Key != EKeys::Up && Key != EKeys::Down && Key != EKeys::Tab)
	{
		return false; // on ne s'intéresse qu'à ces trois touches
	}

	UHP_ChatDevSubsystem* Sub = Owner.Get();
	if (!Sub)
	{
		return false;
	}

	// Le widget focus pendant la frappe est le SEditableText (mono-ligne) interne de la boîte de chat.
	const TSharedPtr<SWidget> Focused = SlateApp.GetKeyboardFocusedWidget();
	if (!Focused.IsValid())
	{
		return false;
	}

	const FName Type = Focused->GetType();

	// [DIAG TEMPORAIRE] révèle le vrai type du widget focus quand on presse Haut/Bas/Tab.
	UE_LOG(LogHPChatInput, Warning, TEXT("[HP][DIAG] key=%s  focusedType=%s"),
		*Key.ToString(), *Type.ToString());

	// Match EXACT (un cast vers SEditableText depuis p.ex. SEditableTextBox planterait : l'un
	// CONTIENT l'autre, il n'en hérite pas). Le log DIAG ci-dessus révèle le vrai type ; si ce
	// n'est ni l'un ni l'autre, on l'ajoutera précisément après lecture du log.
	const bool bSingle = (Type == TEXT("SEditableText"));
	const bool bMulti = (Type == TEXT("SMultiLineEditableText"));
	if (!bSingle && !bMulti)
	{
		return false; // pas un champ de saisie -> on laisse passer
	}

	// Lecture / écriture du texte, en abstrayant mono-ligne vs multi-ligne.
	auto ReadText = [&]() -> FString
	{
		return bSingle
			? StaticCastSharedPtr<SEditableText>(Focused)->GetText().ToString()
			: StaticCastSharedPtr<SMultiLineEditableText>(Focused)->GetText().ToString();
	};
	auto WriteText = [&](const FString& NewText)
	{
		const FText AsText = FText::FromString(NewText);
		if (bSingle)
		{
			StaticCastSharedPtr<SEditableText>(Focused)->SetText(AsText);
		}
		else
		{
			StaticCastSharedPtr<SMultiLineEditableText>(Focused)->SetText(AsText);
		}
	};

	const FString Current = ReadText();

	// --- Tab : autocomplétion de commande -------------------------------------------------
	if (Key == EKeys::Tab)
	{
		// Ne touche pas aux autres champs de saisie : on n'agit que sur une commande "/...".
		if (!Current.StartsWith(TEXT("/")))
		{
			return false;
		}

		FString Completed;
		TArray<FString> Candidates;
		if (Sub->AutocompleteCommand(Current, Completed, Candidates))
		{
			WriteText(Completed);
			if (Candidates.Num() > 1)
			{
				Sub->PrintLocalChatLine(FString::Printf(TEXT("Commandes : %s"), *FString::Join(Candidates, TEXT("  "))));
			}
		}
		// On consomme Tab dans tous les cas (sinon Tab changerait le focus du widget).
		return true;
	}

	// --- Haut / Bas : navigation dans l'historique ----------------------------------------
	// Garde-fou : on n'intercepte que si la boîte est vide ou contient une commande "/...",
	// pour ne pas détourner Haut/Bas dans un champ de renommage, une recherche, etc.
	if (!Current.IsEmpty() && !Current.StartsWith(TEXT("/")))
	{
		return false;
	}

	FString OutText;
	const bool bHandled = (Key == EKeys::Up)
		? Sub->NavigateOlder(Current, OutText)
		: Sub->NavigateNewer(Current, OutText);

	if (bHandled)
	{
		WriteText(OutText);
		return true;
	}
	return false;
}
