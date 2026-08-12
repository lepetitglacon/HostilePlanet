#include "Chat/HP_ChatInputProcessor.h"

#include "Chat/HP_ChatDevSubsystem.h"
#include "UI/HP_DevPanel.h"

#include "InputCoreTypes.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SEditableText.h"
#include "Widgets/Text/SMultiLineEditableText.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPChatInput, Log, All);

/**
 * Raccourci d'ouverture du panneau de dev (`/panel`).
 *
 * POURQUOI ICI et pas dans un processor à part : ce processor est déjà le seul endroit du mod qui
 * voit le clavier AVANT les widgets, et il est déjà enregistré dès qu'un PlayerController apparaît.
 * En ajouter un second pour une touche coûterait un deuxième cycle de vie à tenir pour rien.
 *
 * POURQUOI ON CONSOMME LA TOUCHE (return true) : le jeu ne la voit alors jamais, donc peu importe
 * que Satisfactory ait un bind dessus — il n'y a pas de conflit possible. C'est aussi ce qui rend le
 * choix de la touche sans risque : pour en changer, une seule ligne à modifier ici.
 *
 * Une FONCTION et pas une constante globale : `EKeys::F7` est un statique d'un AUTRE module
 * (InputCore). Une globale à nous pourrait s'initialiser avant lui et copier une touche vide, sans
 * rien signaler — le raccourci ne répondrait simplement jamais. Lue à l'exécution, la question ne
 * se pose pas.
 */
static const FKey& HP_PanelToggleKey()
{
	return EKeys::F7;
}

namespace
{
	/**
	 * Le champ de saisie qui a le focus clavier, s'il est d'un type qu'on sait lire/écrire.
	 * Match EXACT (un cast vers SEditableText depuis p.ex. SEditableTextBox planterait : l'un
	 * CONTIENT l'autre, il n'en hérite pas). Les deux types ci-dessous sont ceux qu'on a
	 * effectivement observés au log ; si un jour la boîte de chat en expose un troisième, il
	 * faudra le lire avant de l'ajouter — pas le deviner.
	 */
	TSharedPtr<SWidget> FocusedEditableText(FSlateApplication& SlateApp, bool& bOutSingleLine)
	{
		const TSharedPtr<SWidget> Focused = SlateApp.GetKeyboardFocusedWidget();
		if (!Focused.IsValid())
		{
			return nullptr;
		}
		const FName Type = Focused->GetType();
		bOutSingleLine = (Type == TEXT("SEditableText"));
		if (bOutSingleLine || Type == TEXT("SMultiLineEditableText"))
		{
			return Focused;
		}
		return nullptr;
	}

	FString ReadEditableText(const TSharedPtr<SWidget>& Widget, bool bSingleLine)
	{
		return bSingleLine
			? StaticCastSharedPtr<SEditableText>(Widget)->GetText().ToString()
			: StaticCastSharedPtr<SMultiLineEditableText>(Widget)->GetText().ToString();
	}

	void WriteEditableText(const TSharedPtr<SWidget>& Widget, bool bSingleLine, const FString& NewText)
	{
		const FText AsText = FText::FromString(NewText);
		if (bSingleLine)
		{
			StaticCastSharedPtr<SEditableText>(Widget)->SetText(AsText);
		}
		else
		{
			StaticCastSharedPtr<SMultiLineEditableText>(Widget)->SetText(AsText);
		}
	}
}

FHP_ChatInputProcessor::FHP_ChatInputProcessor(UHP_ChatDevSubsystem* InOwner)
	: Owner(InOwner)
{
}

void FHP_ChatInputProcessor::Tick(const float DeltaTime, FSlateApplication& SlateApp, TSharedRef<ICursor> Cursor)
{
	// Le popup se pilote par SONDAGE et non par touche : le texte de la boîte change aussi par
	// collage, effacement maintenu, etc. Lire l'état une fois par frame couvre tous les cas, et le
	// popup ne se reconstruit que quand le contenu change réellement (voir FHP_CommandPopup::Show).
	UHP_ChatDevSubsystem* Sub = Owner.Get();
	if (!Sub)
	{
		return;
	}

	bool bSingle = false;
	const TSharedPtr<SWidget> Focused = FocusedEditableText(SlateApp, bSingle);
	if (!Focused.IsValid())
	{
		Sub->TickCommandPopup(false, FString(), FVector2D::ZeroVector);
		return;
	}

	// Même compromis que pour l'historique : n'importe quel champ de saisie du jeu passe ici, mais
	// seul un texte "/xxx" ouvre le popup — personne ne renomme un train en "/quelquechose".
	Sub->TickCommandPopup(true, ReadEditableText(Focused, bSingle),
		FVector2D(Focused->GetCachedGeometry().GetAbsolutePosition()));
}

bool FHP_ChatInputProcessor::HandleKeyDownEvent(FSlateApplication& SlateApp, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();

	// --- Panneau de dev : bascule au clavier ----------------------------------------------
	// AVANT le filtre ci-dessous : le panneau doit s'ouvrir quand le chat est fermé, donc sans
	// qu'un champ de saisie ait le focus — c'est justement le cas que le reste de cette fonction
	// exige. Seul garde-fou : ne pas voler la touche à une saisie en cours (renommage, recherche).
	if (Key == HP_PanelToggleKey())
	{
		const TSharedPtr<SWidget> FocusedNow = SlateApp.GetKeyboardFocusedWidget();
		const FName FocusedNowType = FocusedNow.IsValid() ? FocusedNow->GetType() : NAME_None;
		const bool bTyping = (FocusedNowType == TEXT("SEditableText") || FocusedNowType == TEXT("SMultiLineEditableText"));

		if (!bTyping)
		{
			FHP_DevPanel::Show(Owner.Get(), !FHP_DevPanel::IsShown());
			return true;
		}
		return false;
	}

	if (Key != EKeys::Up && Key != EKeys::Down && Key != EKeys::Tab && Key != EKeys::Escape)
	{
		return false; // on ne s'intéresse qu'à ces quatre touches
	}

	UHP_ChatDevSubsystem* Sub = Owner.Get();
	if (!Sub)
	{
		return false;
	}

	// Le widget focus pendant la frappe est le SEditableText (mono-ligne) interne de la boîte de chat.
	bool bSingle = false;
	const TSharedPtr<SWidget> Focused = FocusedEditableText(SlateApp, bSingle);
	if (!Focused.IsValid())
	{
		return false; // pas un champ de saisie -> on laisse passer
	}

	const FString Current = ReadEditableText(Focused, bSingle);

	// --- Échap : ferme le popup (le chat, lui, reste ouvert) ------------------------------
	if (Key == EKeys::Escape)
	{
		if (Sub->IsCommandPopupOpen())
		{
			Sub->DismissCommandPopup();
			return true; // consommé : le prochain Échap, popup fermé, fermera le chat normalement
		}
		return false;
	}

	// --- Tab : complète la commande surlignée du popup ------------------------------------
	if (Key == EKeys::Tab)
	{
		// Ne touche pas aux autres champs de saisie : on n'agit que sur une commande "/...".
		if (!Current.StartsWith(TEXT("/")))
		{
			return false;
		}

		FString Selected;
		if (Sub->GetCommandPopupSelected(Selected))
		{
			// L'espace final enchaîne : si le chemin complété a des sous-commandes plus profondes,
			// le popup les montre à la frame suivante ; sinon il se ferme (plus rien ne matche).
			WriteEditableText(Focused, bSingle, FString::Printf(TEXT("/%s "), *Selected));
		}
		else
		{
			// Popup fermé par Échap (ou pas encore ouvert) : Tab le (r)ouvre au prochain Tick.
			Sub->ReopenCommandPopup();
		}
		// On consomme Tab dans tous les cas (sinon Tab changerait le focus du widget).
		return true;
	}

	// --- Haut / Bas : sélection du popup s'il est ouvert, sinon historique ----------------
	if (Sub->IsCommandPopupOpen())
	{
		Sub->MoveCommandPopupSelection(Key == EKeys::Up ? -1 : +1);
		return true;
	}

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
		WriteEditableText(Focused, bSingle, OutText);
		return true;
	}
	return false;
}
