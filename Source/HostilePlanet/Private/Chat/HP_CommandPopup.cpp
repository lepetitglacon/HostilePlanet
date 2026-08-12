#include "Chat/HP_CommandPopup.h"

#include "Chat/HP_ChatDevSubsystem.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// Même palette que FHP_DevPanel — le popup doit avoir l'air de venir du même outil.
	const FLinearColor PopupColBackground(0.03f, 0.04f, 0.06f, 0.88f); // plus opaque que le panneau : il se pose sur le chat, pas sur l'usine
	const FLinearColor PopupColText(0.90f, 0.95f, 1.00f);
	const FLinearColor PopupColDim(0.55f, 0.60f, 0.68f);
	const FLinearColor PopupColAccent(1.00f, 0.62f, 0.16f);
	const FLinearColor PopupColSelectedBg(1.00f, 0.62f, 0.16f, 0.92f);
	const FLinearColor PopupColSelectedText(0.05f, 0.05f, 0.07f);
	const FLinearColor PopupColRowBg(0.f, 0.f, 0.f, 0.f);

	constexpr float PopupBoxWidth = 560.f;
	constexpr float PopupGapAboveInput = 6.f;

	/** Lignes visibles au maximum ; au-delà, une fenêtre glisse pour suivre la sélection. */
	constexpr int32 PopupMaxVisibleRows = 8;

	class SHP_CommandPopupWidget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHP_CommandPopupWidget) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs)
		{
			ChildSlot
			[
				// Slot plein écran (AddViewportWidgetContent) : on ancre en bas-gauche et on remonte
				// le popup au-dessus de la boîte de saisie par le padding bas, recalculé à chaque
				// frame — comme ça il suit la boîte même si la résolution ou l'UI du jeu bouge.
				SNew(SOverlay)
				.Visibility(EVisibility::HitTestInvisible) // jamais de souris ni de focus : le chat garde le clavier
				+ SOverlay::Slot()
				.HAlign(HAlign_Left)
				.VAlign(VAlign_Bottom)
				.Padding(MakeAttributeSP(this, &SHP_CommandPopupWidget::ComputeAnchorPadding))
				[
					SNew(SBox)
					.WidthOverride(PopupBoxWidth)
					[
						SNew(SBorder)
						.BorderBackgroundColor(PopupColBackground)
						.Padding(FMargin(4.f))
						[
							SAssignNew(Rows, SVerticalBox)
						]
					]
				]
			];
		}

		void SetAnchor(const FVector2D& InputTopLeftAbsolute)
		{
			AnchorAbsolute = InputTopLeftAbsolute;
		}

		void SetEntries(const TArray<FHP_ChatCommandCandidate>& Entries, int32 SelectedIndex)
		{
			Rows->ClearChildren();

			// Fenêtre glissante : la sélection reste visible, avec un peu de contexte au-dessus.
			int32 First = 0;
			if (Entries.Num() > PopupMaxVisibleRows)
			{
				First = FMath::Clamp(SelectedIndex - PopupMaxVisibleRows / 2, 0, Entries.Num() - PopupMaxVisibleRows);
			}
			const int32 Last = FMath::Min(First + PopupMaxVisibleRows, Entries.Num());

			if (First > 0)
			{
				AddInfoRow(FString::Printf(TEXT("… %d au-dessus"), First));
			}

			for (int32 i = First; i < Last; ++i)
			{
				const bool bSelected = (i == SelectedIndex);
				const FHP_ChatCommandCandidate& Entry = Entries[i];

				Rows->AddSlot()
				.AutoHeight()
				[
					SNew(SBorder)
					.BorderBackgroundColor(bSelected ? PopupColSelectedBg : PopupColRowBg)
					.Padding(FMargin(8.f, 3.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
							.ColorAndOpacity(bSelected ? PopupColSelectedText : PopupColAccent)
							.Text(FText::FromString(FString::Printf(TEXT("/%s"), *Entry.Name)))
						]
						// La signature restante ([all], <n>...) : ce qu'il y a encore à taper après
						// le chemin. Affichage seul — Tab n'insère que le chemin.
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(6.f, 0.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
							.ColorAndOpacity(bSelected ? PopupColSelectedText : PopupColText)
							.Text(FText::FromString(Entry.Args))
							.Visibility(Entry.Args.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						.VAlign(VAlign_Center)
						.Padding(FMargin(10.f, 0.f, 0.f, 0.f))
						[
							SNew(STextBlock)
							.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
							.ColorAndOpacity(bSelected ? PopupColSelectedText : PopupColDim)
							.Text(FText::FromString(Entry.Usage))
							.Clipping(EWidgetClipping::ClipToBounds) // un Usage trop long ne déforme pas le popup
						]
					]
				];
			}

			if (Last < Entries.Num())
			{
				AddInfoRow(FString::Printf(TEXT("… %d en dessous"), Entries.Num() - Last));
			}

			AddInfoRow(TEXT("Haut/Bas : choisir    Tab : completer    Echap : fermer"));
		}

	private:
		FMargin ComputeAnchorPadding() const
		{
			// L'overlay est plein écran : sa géométrie locale EST le viewport. On y convertit
			// l'ancre absolue de la boîte de chat, puis on pousse le popup depuis le bas.
			const FGeometry& Geo = GetCachedGeometry();
			const FVector2D Local = Geo.AbsoluteToLocal(AnchorAbsolute);
			const float Bottom = FMath::Max(0.f, Geo.GetLocalSize().Y - Local.Y + PopupGapAboveInput);
			return FMargin(FMath::Max(0.f, Local.X), 0.f, 0.f, Bottom);
		}

		void AddInfoRow(const FString& Line)
		{
			Rows->AddSlot()
			.AutoHeight()
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 8))
				.ColorAndOpacity(PopupColDim)
				.Margin(FMargin(8.f, 2.f))
				.Text(FText::FromString(Line))
			];
		}

		TSharedPtr<SVerticalBox> Rows;
		FVector2D AnchorAbsolute = FVector2D::ZeroVector;
	};

	TSharedPtr<SHP_CommandPopupWidget> GPopupWidget;
	bool GPopupShown = false;

	// Empreinte du dernier contenu affiché : Show() est appelé à chaque frame par le tick du
	// subsystem, on ne reconstruit les lignes que si quelque chose a réellement changé.
	int32 GPopupLastSelected = INDEX_NONE;
	TArray<FString> GPopupLastNames;
}

void FHP_CommandPopup::Show(const TArray<FHP_ChatCommandCandidate>& Entries, int32 SelectedIndex,
	const FVector2D& InputTopLeftAbsolute)
{
	if (!GEngine || !GEngine->GameViewport || Entries.Num() == 0)
	{
		return;
	}

	if (!GPopupWidget.IsValid())
	{
		GPopupWidget = SNew(SHP_CommandPopupWidget);
	}

	if (!GPopupShown)
	{
		// Au-dessus du panneau de dev (1001) : si les deux sont ouverts, c'est le popup qu'on lit.
		GEngine->GameViewport->AddViewportWidgetContent(GPopupWidget.ToSharedRef(), 1002);
		GPopupShown = true;
		GPopupLastSelected = INDEX_NONE; // force la (re)construction des lignes
		GPopupLastNames.Reset();
	}

	GPopupWidget->SetAnchor(InputTopLeftAbsolute); // l'ancre, elle, se met à jour à chaque appel : c'est gratuit

	TArray<FString> Names;
	Names.Reserve(Entries.Num());
	for (const FHP_ChatCommandCandidate& Entry : Entries)
	{
		Names.Add(Entry.Name);
	}
	if (SelectedIndex != GPopupLastSelected || Names != GPopupLastNames)
	{
		GPopupWidget->SetEntries(Entries, SelectedIndex);
		GPopupLastSelected = SelectedIndex;
		GPopupLastNames = MoveTemp(Names);
	}
}

void FHP_CommandPopup::Hide()
{
	if (GPopupShown && GPopupWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(GPopupWidget.ToSharedRef());
	}
	GPopupWidget.Reset();
	GPopupShown = false;
	GPopupLastSelected = INDEX_NONE;
	GPopupLastNames.Reset();
}

bool FHP_CommandPopup::IsShown()
{
	return GPopupShown;
}
