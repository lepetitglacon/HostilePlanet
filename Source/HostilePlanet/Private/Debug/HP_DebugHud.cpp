#include "Debug/HP_DebugHud.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	struct FHP_DebugSection
	{
		FName Key;
		FHP_DebugSectionDelegate Provider;
		bool bEnabled = true;
	};

	/**
	 * Les sections, dans l'ordre d'enregistrement. Un TArray et pas une TMap : l'ordre d'affichage
	 * doit être stable d'une frame à l'autre, sinon le panneau danse et devient illisible.
	 *
	 * Statique et hors UObject : le HUD survit aux chargements de partie, et les systèmes qui s'y
	 * branchent le font depuis leur BeginPlay sans avoir à trouver un acteur.
	 */
	TArray<FHP_DebugSection> GSections;

	TSharedPtr<SWidget> GHudWidget;
	bool GShown = false;

	FHP_DebugSection* FindSection(FName Key)
	{
		return GSections.FindByPredicate([Key](const FHP_DebugSection& S) { return S.Key == Key; });
	}
}

void FHP_DebugHud::RegisterSection(FName Key, FHP_DebugSectionDelegate Provider)
{
	if (FHP_DebugSection* Existing = FindSection(Key))
	{
		// Ré-enregistrement (rechargement de partie : le subsystem repasse par BeginPlay) : on
		// remplace le délégué, qui pointe sur le nouvel acteur, en gardant la place et l'état.
		Existing->Provider = Provider;
		return;
	}

	GSections.Add(FHP_DebugSection{ Key, Provider, true });
}

void FHP_DebugHud::UnregisterSection(FName Key)
{
	GSections.RemoveAll([Key](const FHP_DebugSection& S) { return S.Key == Key; });
}

bool FHP_DebugHud::SetSectionEnabled(FName Key, bool bEnabled)
{
	if (FHP_DebugSection* Section = FindSection(Key))
	{
		Section->bEnabled = bEnabled;
		return true;
	}
	return false;
}

void FHP_DebugHud::GetSections(TArray<TPair<FName, bool>>& OutSections)
{
	OutSections.Reset();
	for (const FHP_DebugSection& Section : GSections)
	{
		OutSections.Emplace(Section.Key, Section.bEnabled);
	}
}

void FHP_DebugHud::BuildSectionLines(FName Key, TArray<FString>& OutLines)
{
	OutLines.Reset();

	if (const FHP_DebugSection* Section = FindSection(Key))
	{
		if (Section->Provider.IsBound())
		{
			Section->Provider.Execute(OutLines);
		}
	}
}

FText FHP_DebugHud::BuildText()
{
	TArray<FString> Lines;
	TArray<FString> SectionLines;

	for (const FHP_DebugSection& Section : GSections)
	{
		if (!Section.bEnabled || !Section.Provider.IsBound())
		{
			continue;
		}

		SectionLines.Reset();
		Section.Provider.Execute(SectionLines);

		// Une section muette n'imprime même pas son titre : un HUD plein d'en-têtes vides est
		// pire que pas de HUD.
		if (SectionLines.Num() == 0)
		{
			continue;
		}

		if (Lines.Num() > 0)
		{
			Lines.Add(FString());
		}
		Lines.Add(FString::Printf(TEXT("[%s]"), *Section.Key.ToString()));
		Lines.Append(SectionLines);
	}

	if (Lines.Num() == 0)
	{
		return FText::FromString(TEXT("HUD debug : aucune section active."));
	}

	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

void FHP_DebugHud::Show(const UObject* WorldContext, bool bShow)
{
	if (!GEngine || !GEngine->GameViewport)
	{
		return;
	}

	if (!bShow)
	{
		Shutdown();
		return;
	}

	if (GShown)
	{
		return;
	}

	// Le texte est un ATTRIBUT lié à une lambda : Slate le réévalue à chaque frame. C'est le
	// « dessin à chaque frame » sans timer, sans tick à nous, et sans rien à invalider — le
	// panneau ne peut pas afficher une valeur périmée.
	// AddViewportWidgetContent pose le widget dans un slot PLEIN ÉCRAN : sans ce SVerticalBox
	// d'ancrage, le cadre s'étirerait sur tout l'écran au lieu de se coller en haut à gauche.
	GHudWidget =
		SNew(SVerticalBox)
		.Visibility(EVisibility::HitTestInvisible) // ne vole jamais un clic au jeu
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Left)
		.Padding(FMargin(16.f, 90.f, 0.f, 0.f)) // sous la barre de ressources du jeu
		[
			SNew(SBorder)
			.BorderBackgroundColor(FLinearColor(0.f, 0.f, 0.f, 0.55f))
			.Padding(FMargin(10.f, 8.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 11)) // chasse fixe : les colonnes s'alignent
				.ColorAndOpacity(FLinearColor(0.9f, 0.95f, 1.f))
				.Text_Lambda([]() { return FHP_DebugHud::BuildText(); })
			]
		];

	// ZOrder élevé : au-dessus du HUD du jeu, sinon il passe sous les panneaux d'inventaire.
	GEngine->GameViewport->AddViewportWidgetContent(GHudWidget.ToSharedRef(), 1000);
	GShown = true;
}

bool FHP_DebugHud::IsShown()
{
	return GShown;
}

void FHP_DebugHud::Shutdown()
{
	if (GHudWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(GHudWidget.ToSharedRef());
	}
	GHudWidget.Reset();
	GShown = false;
}
