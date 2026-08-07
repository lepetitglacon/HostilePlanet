#include "Fauna/HP_AssaultBanner.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	TSharedPtr<SWidget> GBannerWidget;
	FString GBannerText;
}

void FHP_AssaultBanner::SetText(const FString& Text)
{
	GBannerText = Text;

	if (Text.IsEmpty())
	{
		Shutdown();
		return;
	}

	if (GBannerWidget.IsValid() || !GEngine || !GEngine->GameViewport)
	{
		return; // déjà posé : l'attribut lié relira GBannerText tout seul
	}

	GBannerWidget =
		SNew(SVerticalBox)
		.Visibility(EVisibility::HitTestInvisible) // ne vole jamais un clic au jeu
		+ SVerticalBox::Slot()
		.AutoHeight()
		.HAlign(HAlign_Center)
		.Padding(FMargin(0.f, 42.f, 0.f, 0.f)) // sous la boussole du jeu
		[
			SNew(SBorder)
			.BorderBackgroundColor(FLinearColor(0.35f, 0.f, 0.f, 0.7f))
			.Padding(FMargin(14.f, 8.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
				.ColorAndOpacity(FLinearColor(1.f, 0.85f, 0.75f))
				.Justification(ETextJustify::Center)
				.Text_Lambda([]() { return FText::FromString(GBannerText); })
			]
		];

	GEngine->GameViewport->AddViewportWidgetContent(GBannerWidget.ToSharedRef(), 990);
}

void FHP_AssaultBanner::Shutdown()
{
	if (GBannerWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(GBannerWidget.ToSharedRef());
	}
	GBannerWidget.Reset();
}
