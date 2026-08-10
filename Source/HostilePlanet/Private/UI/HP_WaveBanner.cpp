#include "UI/HP_WaveBanner.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "Widgets/Images/SImage.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"

namespace
{
	// --- État partagé -----------------------------------------------------------
	//
	// Les cartes vivent ICI, pas dans les widgets : un widget ne détient jamais de donnée de jeu,
	// il la lit. C'est ce qui permet de ne reconstruire la liste que quand sa COMPOSITION change
	// (une vague apparaît, disparaît, change de phase) et de laisser les valeurs continues —
	// distance, remplissage, opacité — passer par des attributs liés relus à chaque frame.

	TArray<FHP_WaveBannerEntry> GEntries;

	/** Composition affichée par les widgets en place : clés + phases. Différente = on reconstruit. */
	FString GSignature;

	TSharedPtr<SWidget> GRoot;
	TSharedPtr<SVerticalBox> GList;

	/** La carte d'une vague, ou rien si elle vient de partir (le widget survit une frame de plus). */
	const FHP_WaveBannerEntry* FindEntry(const FName& Key)
	{
		return GEntries.FindByPredicate([&Key](const FHP_WaveBannerEntry& E) { return E.Key == Key; });
	}

	// --- Palette ----------------------------------------------------------------
	// Reprise du panneau de dev : fond translucide (l'usine reste visible derrière), texte quasi
	// opaque. Une couleur PAR PHASE, portée à la fois par le liseré, le titre et la barre — sur un
	// HUD posé au-dessus d'un monde orange, une seule teinte discrète ne suffit pas à se voir.
	const FLinearColor WaveColCard(0.02f, 0.03f, 0.05f, 0.62f);
	const FLinearColor WaveColTrack(0.16f, 0.17f, 0.20f, 0.85f);
	const FLinearColor WaveColText(0.90f, 0.95f, 1.00f);
	const FLinearColor WaveColDim(0.58f, 0.63f, 0.71f);

	const FLinearColor WaveColIncoming(0.22f, 0.64f, 1.00f); // bleu
	const FLinearColor WaveColAttacking(1.00f, 0.62f, 0.16f); // l'orange Satisfactory
	const FLinearColor WaveColWon(0.34f, 0.90f, 0.46f);
	const FLinearColor WaveColLost(0.92f, 0.22f, 0.26f);

	FLinearColor PhaseColor(EHP_WavePhase Phase)
	{
		switch (Phase)
		{
		case EHP_WavePhase::Attacking: return WaveColAttacking;
		case EHP_WavePhase::Won:       return WaveColWon;
		case EHP_WavePhase::Lost:      return WaveColLost;
		default:                       return WaveColIncoming;
		}
	}

	FString PhaseLabel(EHP_WavePhase Phase)
	{
		switch (Phase)
		{
		case EHP_WavePhase::Attacking: return TEXT("AU CONTACT");
		case EHP_WavePhase::Won:       return TEXT("VAGUE REPOUSSÉE");
		case EHP_WavePhase::Lost:      return TEXT("VAGUE SUBIE");
		default:                       return TEXT("EN APPROCHE");
		}
	}

	/** Durée du balayage de la barre quand une vague se résout. */
	constexpr float OutcomeSweepSeconds = 0.8f;

	/** La carte s'efface sur la dernière seconde et demie de son temps d'affichage. */
	constexpr float OutcomeFadeSeconds = 1.5f;

	/**
	 * L'horloge d'une carte, copiée dans chacun de ses attributs liés.
	 *
	 * Le temps vient d'ICI et non des données : le director ne repasse qu'à 1 Hz, un âge transmis
	 * dans la carte donnerait un balayage en quatre sauts. Une carte de vague résolue est créée à
	 * l'instant de la résolution (c'est ce changement de phase qui reconstruit la liste), donc son
	 * âge propre EST celui de l'issue.
	 */
	struct FHP_CardClock
	{
		FName Key;
		bool bResolved = false;
		double Birth = 0.0;

		float Age() const { return static_cast<float>(FPlatformTime::Seconds() - Birth); }

		/** Avancement du balayage de l'issue, 0..1. */
		float Sweep() const { return FMath::Clamp(Age() / OutcomeSweepSeconds, 0.f, 1.f); }

		/** Opacité : pleine tant que la vague vit, fondu à la fin d'une vague résolue. */
		float Alpha() const
		{
			if (!FindEntry(Key))
			{
				return 0.f; // la carte est partie : le widget s'efface le temps d'être reconstruit
			}
			if (!bResolved)
			{
				return 1.f;
			}
			const float FadeStart = FHP_WaveBanner::OutcomeHoldSeconds - OutcomeFadeSeconds;
			return 1.f - FMath::Clamp((Age() - FadeStart) / OutcomeFadeSeconds, 0.f, 1.f);
		}
	};

	/**
	 * Une couleur passée au fondu de la carte.
	 *
	 * `RenderOpacity` de Slate est un ARGUMENT, pas un attribut : il ne peut pas être relu à chaque
	 * frame. Le fondu se fait donc à la source, sur la couleur de chaque élément — et comme
	 * `STextBlock` et `SImage` prennent tous deux un `FSlateColor` lié, un seul assistant suffit.
	 */
	TAttribute<FSlateColor> Tint(const FHP_CardClock& Clock, const FLinearColor& Color)
	{
		return TAttribute<FSlateColor>::CreateLambda([Clock, Color]()
		{
			FLinearColor Out = Color;
			Out.A *= Clock.Alpha();
			return FSlateColor(Out);
		});
	}

	// --- Briques graphiques ------------------------------------------------------
	//
	// Tout est dessiné avec des aplats de couleur : ni police à symboles — un ✓ absent de la police
	// du jeu s'afficherait en carré vide —, ni brosse d'éditeur, qui n'existe pas en Shipping.
	// `WhiteBrush` est une brosse de couleur pure de `FCoreStyle`, toujours présente. La coche et
	// la croix sont donc DEUX BARRES tournées.

	const FSlateBrush* WhiteBrush()
	{
		return FCoreStyle::Get().GetBrush("WhiteBrush");
	}

	TSharedRef<SWidget> MakeFill(const TAttribute<FSlateColor>& Color)
	{
		return SNew(SImage).Image(WhiteBrush()).ColorAndOpacity(Color);
	}

	TSharedRef<SWidget> MakeStroke(const FHP_CardClock& Clock, float Length, float Thickness, float AngleDeg,
		const FVector2f& Offset, const FLinearColor& Color)
	{
		// La marque se dessine AVEC le balayage de la barre : la couleur monte de 0 à plein sur les
		// mêmes 0,8 s. Une coche qui apparaît d'un coup à la fin ne se lie pas à la barre.
		auto Reveal = TAttribute<FSlateColor>::CreateLambda([Clock, Color]()
		{
			FLinearColor Out = Color;
			Out.A *= Clock.Alpha() * Clock.Sweep();
			return FSlateColor(Out);
		});

		return SNew(SBox)
			.WidthOverride(Length)
			.HeightOverride(Thickness)
			.RenderTransformPivot(FVector2D(0.5f, 0.5f))
			.RenderTransform(TOptional<FSlateRenderTransform>(
				FSlateRenderTransform(FQuat2D(FMath::DegreesToRadians(AngleDeg)), Offset)))
			[
				MakeFill(Reveal)
			];
	}

	/** Coche verte (victoire) ou croix rouge (défaite), dans un carré de 18. */
	TSharedRef<SWidget> MakeOutcomeMark(const FHP_CardClock& Clock, bool bWon)
	{
		TSharedRef<SOverlay> Marks = SNew(SOverlay);

		if (bWon)
		{
			// Une coche = une barre courte qui descend vers la droite, une longue qui remonte.
			Marks->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[ MakeStroke(Clock, 9.f, 2.5f, 45.f, FVector2f(-4.f, 3.f), WaveColWon) ];
			Marks->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[ MakeStroke(Clock, 15.f, 2.5f, -45.f, FVector2f(3.f, 0.f), WaveColWon) ];
		}
		else
		{
			Marks->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[ MakeStroke(Clock, 15.f, 2.5f, 45.f, FVector2f(0.f, 0.f), WaveColLost) ];
			Marks->AddSlot().HAlign(HAlign_Center).VAlign(VAlign_Center)
				[ MakeStroke(Clock, 15.f, 2.5f, -45.f, FVector2f(0.f, 0.f), WaveColLost) ];
		}

		return SNew(SBox).WidthOverride(18.f).HeightOverride(18.f)[ Marks ];
	}

	/** Pastille d'une vague vivante : elle BAT au contact, elle est fixe en approche. */
	TSharedRef<SWidget> MakeLiveDot(EHP_WavePhase Phase)
	{
		const bool bPulse = (Phase == EHP_WavePhase::Attacking);
		const FLinearColor Base = PhaseColor(Phase);

		auto Color = TAttribute<FSlateColor>::CreateLambda([bPulse, Base]()
		{
			if (!bPulse)
			{
				return FSlateColor(Base);
			}
			// Un peu moins de deux battements par seconde : assez pour attirer l'œil, pas assez
			// pour occuper le coin de l'écran pendant tout un assaut.
			const float T = 0.55f + 0.45f * FMath::Sin(static_cast<float>(FPlatformTime::Seconds()) * 6.f);
			return FSlateColor(Base * T);
		});

		return SNew(SBox).WidthOverride(18.f).HeightOverride(18.f)
			.HAlign(HAlign_Center).VAlign(VAlign_Center)
			[
				SNew(SBox).WidthOverride(9.f).HeightOverride(9.f)[ MakeFill(Color) ]
			];
	}

	/**
	 * La barre d'état. Deux fentes de `SHorizontalBox` dont les poids sont des attributs : la pleine
	 * et la vide. `bRightToLeft` échange leur ordre — c'est tout ce qui sépare l'animation de
	 * victoire (la base repousse, gauche → droite) de celle de défaite (la vague passe, droite →
	 * gauche).
	 */
	TSharedRef<SWidget> MakeBar(const FHP_CardClock& Clock, const FLinearColor& Fill, bool bRightToLeft,
		TFunction<float()> Ratio)
	{
		auto FillWeight = TAttribute<float>::CreateLambda([Ratio]()
		{
			return FMath::Clamp(Ratio(), 0.f, 1.f);
		});
		auto EmptyWeight = TAttribute<float>::CreateLambda([Ratio]()
		{
			return 1.f - FMath::Clamp(Ratio(), 0.f, 1.f);
		});

		TSharedRef<SHorizontalBox> Bar = SNew(SHorizontalBox);
		if (bRightToLeft)
		{
			Bar->AddSlot().FillWidth(EmptyWeight)[ MakeFill(Tint(Clock, WaveColTrack)) ];
			Bar->AddSlot().FillWidth(FillWeight)[ MakeFill(Tint(Clock, Fill)) ];
		}
		else
		{
			Bar->AddSlot().FillWidth(FillWeight)[ MakeFill(Tint(Clock, Fill)) ];
			Bar->AddSlot().FillWidth(EmptyWeight)[ MakeFill(Tint(Clock, WaveColTrack)) ];
		}

		return SNew(SBox).HeightOverride(5.f)[ Bar ];
	}

	/** La ligne du bas : ce que la vague coûte au joueur, en clair. */
	FString DetailText(const FHP_WaveBannerEntry& E)
	{
		const int32 Broken = E.BuildingsBroken;
		const int32 Damaged = E.BuildingsDamaged;

		const FString Toll = FString::Printf(TEXT("%d hors service  ·  %d endommagé%s"),
			Broken, Damaged, Damaged > 1 ? TEXT("s") : TEXT(""));

		if (E.Phase == EHP_WavePhase::Won || E.Phase == EHP_WavePhase::Lost)
		{
			return (Broken == 0 && Damaged == 0) ? TEXT("aucun dégât") : Toll;
		}

		if (E.Phase == EHP_WavePhase::Attacking)
		{
			// Au contact, la distance ne dit plus rien : ce qui compte, c'est ce qui casse.
			return (Broken > 0 || Damaged > 0) ? Toll : TEXT("sur vos bâtiments");
		}

		return FString::Printf(TEXT("%.0f m"), E.DistanceMeters);
	}

	/** Une carte de vague. La phase est FIGÉE dans le widget : elle change ⇒ la liste est refaite. */
	TSharedRef<SWidget> MakeCard(const FHP_WaveBannerEntry& Entry)
	{
		const FName Key = Entry.Key;
		const EHP_WavePhase Phase = Entry.Phase;
		const FLinearColor Accent = PhaseColor(Phase);
		const bool bResolved = (Phase == EHP_WavePhase::Won || Phase == EHP_WavePhase::Lost);

		FHP_CardClock Clock;
		Clock.Key = Key;
		Clock.bResolved = bResolved;
		Clock.Birth = FPlatformTime::Seconds();

		// L'icône : coche/croix pour une vague résolue, pastille pour une vague vivante.
		TSharedRef<SWidget> Icon = bResolved
			? MakeOutcomeMark(Clock, Phase == EHP_WavePhase::Won)
			: MakeLiveDot(Phase);

		// La barre : le trajet parcouru en approche, le balayage de l'issue une fois résolue, rien
		// au contact — « il n'y a plus rien à décompter » se dit en n'affichant rien.
		TSharedPtr<SWidget> Bar;
		if (Phase == EHP_WavePhase::Incoming)
		{
			Bar = MakeBar(Clock, Accent, /*bRightToLeft=*/false, [Key]()
			{
				const FHP_WaveBannerEntry* E = FindEntry(Key);
				return E ? E->Progress : 0.f;
			});
		}
		else if (bResolved)
		{
			// Victoire : la base repousse, la barre part de la GAUCHE. Défaite : la vague passe,
			// elle part de la DROITE. Le sens de lecture porte l'issue autant que la couleur.
			Bar = MakeBar(Clock, Accent, /*bRightToLeft=*/(Phase == EHP_WavePhase::Lost),
				[Clock]() { return Clock.Sweep(); });
		}

		TSharedRef<SVerticalBox> Body =
			SNew(SVerticalBox)
			+ SVerticalBox::Slot()
			.AutoHeight()
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(Tint(Clock, Accent))
					.Text(FText::FromString(PhaseLabel(Phase)))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity(Tint(Clock, WaveColText))
					.Text_Lambda([Key]()
					{
						const FHP_WaveBannerEntry* E = FindEntry(Key);
						return FText::FromString(E ? FString::Printf(TEXT("%d"), E->MobCount) : FString());
					})
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				.Padding(FMargin(3.f, 0.f, 0.f, 0.f))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(Tint(Clock, WaveColDim))
					.Text(FText::FromString(TEXT("mobs")))
				]
			];

		if (Bar.IsValid())
		{
			Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 5.f, 0.f, 0.f))[ Bar.ToSharedRef() ];
		}

		Body->AddSlot().AutoHeight().Padding(FMargin(0.f, 4.f, 0.f, 0.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
				.ColorAndOpacity(Tint(Clock, WaveColDim))
				.Text_Lambda([Key]()
				{
					const FHP_WaveBannerEntry* E = FindEntry(Key);
					return FText::FromString(E ? DetailText(*E) : FString());
				})
			];

		return SNew(SBox)
			.WidthOverride(236.f)
			[
				SNew(SHorizontalBox)
				// Le liseré : la couleur de phase sur toute la hauteur, lisible du coin de l'œil
				// même quand le texte se perd sur un fond clair.
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SBox).WidthOverride(3.f)[ MakeFill(Tint(Clock, Accent)) ]
				]
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				[
					SNew(SBorder)
					.BorderBackgroundColor(Tint(Clock, WaveColCard))
					.Padding(FMargin(8.f, 6.f))
					[
						SNew(SHorizontalBox)
						+ SHorizontalBox::Slot()
						.AutoWidth()
						.VAlign(VAlign_Center)
						.Padding(FMargin(0.f, 0.f, 8.f, 0.f))
						[
							Icon
						]
						+ SHorizontalBox::Slot()
						.FillWidth(1.f)
						[
							Body
						]
					]
				]
			];
	}

	/** Ce qui déclenche une reconstruction : les vagues présentes et leur phase, rien d'autre. */
	FString MakeSignature(const TArray<FHP_WaveBannerEntry>& Entries)
	{
		FString Out;
		for (const FHP_WaveBannerEntry& E : Entries)
		{
			Out += FString::Printf(TEXT("%s:%d|"), *E.Key.ToString(), static_cast<int32>(E.Phase));
		}
		return Out;
	}
}

void FHP_WaveBanner::SetEntries(const TArray<FHP_WaveBannerEntry>& Entries)
{
	GEntries = Entries;

	if (Entries.Num() == 0)
	{
		Shutdown();
		return;
	}

	if (!GRoot.IsValid())
	{
		if (!GEngine || !GEngine->GameViewport)
		{
			return; // pas de viewport (chargement) : on réessaiera au prochain passage
		}

		GRoot =
			SNew(SVerticalBox)
			.Visibility(EVisibility::HitTestInvisible) // ne vole jamais un clic au jeu
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			// À GAUCHE. La boussole du jeu occupe le haut du CENTRE, c'est-à-dire l'endroit exact
			// où le joueur regarde pour se déplacer : un bandeau posé dessus gênait la conduite au
			// moment précis où il faut courir vers sa base.
			.Padding(FMargin(28.f, 120.f, 0.f, 0.f))
			[
				SAssignNew(GList, SVerticalBox)
			];

		GSignature.Reset();
		GEngine->GameViewport->AddViewportWidgetContent(GRoot.ToSharedRef(), 990);
	}

	const FString Signature = MakeSignature(Entries);
	if (Signature == GSignature || !GList.IsValid())
	{
		return; // même composition : les attributs liés font tout le travail
	}
	GSignature = Signature;

	GList->ClearChildren();
	for (const FHP_WaveBannerEntry& Entry : Entries)
	{
		GList->AddSlot().AutoHeight().Padding(FMargin(0.f, 0.f, 0.f, 6.f))[ MakeCard(Entry) ];
	}
}

void FHP_WaveBanner::Shutdown()
{
	if (GRoot.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(GRoot.ToSharedRef());
	}
	GRoot.Reset();
	GList.Reset();
	GSignature.Reset();
	GEntries.Reset();
}
