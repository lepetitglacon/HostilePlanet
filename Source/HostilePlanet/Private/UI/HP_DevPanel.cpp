#include "UI/HP_DevPanel.h"

#include "Debug/HP_DebugHud.h"
#include "FGPlayerController.h"
#include "Player/SMLRemoteCallObject.h"

// Les interrupteurs lisent l'état réel de chaque système — d'où ces includes. C'est le prix du
// choix de déclarer les onglets par défaut ICI plutôt que dans huit BeginPlay : le panneau connaît
// les systèmes, les systèmes ignorent le panneau. Un système qui veut reprendre la main sur son
// onglet le fait avec RegisterTab, et cette liste n'a pas à grossir.
#include "Fauna/HP_FaunaDirector.h"
#include "Nests/HP_NestComponent.h"
#include "Nests/HP_NestDirector.h"
#include "Threat/HP_ThreatSubsystem.h"
#include "Fauna/HP_FaunaDirector.h"

#include "Engine/Engine.h"
#include "Engine/GameViewportClient.h"
#include "Styling/CoreStyle.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SCompoundWidget.h"
#include "Widgets/Input/SButton.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SScrollBox.h"
#include "Widgets/Layout/SWidgetSwitcher.h"
#include "Widgets/Layout/SWrapBox.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogHPDevPanel, Log, All);

namespace
{
	/** Onglets déclarés, dans l'ordre d'enregistrement (l'ordre des onglets doit être stable). */
	TArray<FHP_PanelTab> GTabs;

	TSharedPtr<SWidget> GPanelWidget;
	TWeakObjectPtr<AFGPlayerController> GPlayerController;
	bool GShown = false;
	bool GDefaultTabsDeclared = false;

	// Palette. Les FONDS sont translucides (même 0.55 que FHP_DebugHud) pour garder l'usine
	// visible derrière ; le TEXTE et les BOUTONS restent quasi opaques, sinon le panneau devient
	// joli et illisible. C'est la seule raison pour laquelle ces alphas diffèrent.
	const FLinearColor ColBackground(0.03f, 0.04f, 0.06f, 0.55f);
	const FLinearColor ColHeader(0.08f, 0.10f, 0.14f, 0.62f);
	const FLinearColor ColContent(0.00f, 0.00f, 0.00f, 0.35f); // se cumule avec le fond
	const FLinearColor ColText(0.90f, 0.95f, 1.00f);
	const FLinearColor ColDim(0.55f, 0.60f, 0.68f);
	const FLinearColor ColAccent(1.00f, 0.62f, 0.16f); // l'orange Satisfactory
	const FLinearColor ColTabIdle(0.16f, 0.18f, 0.22f, 0.88f);
	const FLinearColor ColButton(0.20f, 0.24f, 0.30f, 0.88f);

	// Interrupteurs : la COULEUR DU FOND porte l'état, le texte ON/OFF le confirme. Deux canaux
	// pour la même information, parce qu'un panneau translucide posé sur une usine orange ne peut
	// pas se reposer sur la seule teinte.
	const FLinearColor ColSwitchOn(0.10f, 0.34f, 0.16f, 0.92f);
	const FLinearColor ColSwitchOff(0.17f, 0.18f, 0.21f, 0.88f);
	const FLinearColor ColSwitchOnText(0.45f, 1.00f, 0.55f);
	const FLinearColor ColSwitchOffText(0.50f, 0.55f, 0.62f);

	/**
	 * Contexte de monde des interrupteurs. Le PlayerController local est posé à l'ouverture du
	 * panneau ; sans lui (menu principal, partie non chargée) on ne résout aucun subsystem, et les
	 * switches s'affichent simplement éteints.
	 */
	UObject* PanelContext()
	{
		return GPlayerController.Get();
	}

	/**
	 * Ancrage : haut-gauche, sous la barre de ressources du jeu — exactement le même que
	 * FHP_DebugHud, dont ce panneau est la version cliquable. Les deux se superposent donc si on
	 * les affiche ensemble : c'est voulu, l'onglet "HUD" est là pour couper l'un des deux.
	 */
	const FMargin PanelMargin(16.f, 90.f, 0.f, 0.f);
	constexpr float PanelWidth = 940.f;
	constexpr float PanelHeight = 620.f;

	FHP_PanelTab* FindTab(FName Key)
	{
		return GTabs.FindByPredicate([Key](const FHP_PanelTab& T) { return T.Key == Key; });
	}

	/**
	 * Délégué d'état branché sur un getter de subsystem. Tous les subsystems du mod exposent le
	 * même `static T* Get(const UObject*)`, d'où le template : une ligne par interrupteur au lieu
	 * de six, et surtout aucune occasion de se tromper de garde-fou en les recopiant.
	 *
	 * Subsystem absent (partie non chargée) = `false`, jamais un crash : le panneau s'ouvre au menu
	 * principal comme en jeu.
	 */
	template <typename TSubsystem>
	FHP_PanelStateDelegate SubsystemSwitch(bool (TSubsystem::*Getter)() const)
	{
		return FHP_PanelStateDelegate::CreateLambda([Getter]()
		{
			UObject* Ctx = PanelContext();
			TSubsystem* Subsystem = Ctx ? TSubsystem::Get(Ctx) : nullptr;
			return Subsystem ? (Subsystem->*Getter)() : false;
		});
	}

	/**
	 * Les onglets livrés avec le mod. Déclarés ici et pas dans chaque système : ça évite de toucher
	 * huit fichiers pour livrer le panneau, et chaque système reste libre de remplacer son onglet
	 * par un RegisterTab plus riche depuis son BeginPlay (même clé -> remplacement).
	 *
	 * Les commandes sont celles que les commandes de chat déclarent elles-mêmes dans leur `Usage` :
	 * un bouton qui enverrait une sous-commande inventée répondrait "BAD_ARGUMENTS", ce qui est le
	 * meilleur moyen de rendre le panneau inutile.
	 */
	void EnsureDefaultTabs()
	{
		if (GDefaultTabsDeclared)
		{
			return;
		}
		GDefaultTabsDeclared = true;

		auto Declare = [](FName Key, const TCHAR* Title,
			TArray<FHP_PanelSwitch> Switches, TArray<FHP_PanelButton> Buttons)
		{
			// Un système qui a déjà déclaré son propre onglet garde le sien.
			if (FindTab(Key))
			{
				return;
			}

			FHP_PanelTab Tab;
			Tab.Key = Key;
			Tab.Title = FText::FromString(Title);
			Tab.Switches = MoveTemp(Switches);
			Tab.Buttons = MoveTemp(Buttons);
			GTabs.Add(MoveTemp(Tab));
		};

		Declare(TEXT("threat"), TEXT("Menace"),
		{
			{ TEXT("Calcul auto"), TEXT("threat auto on"), TEXT("threat auto off"),
				TEXT("Coupe pour poser une valeur a la main et la voir RESTER"),
				SubsystemSwitch(&AHP_ThreatSubsystem::IsAutoComputeEnabled) },
			{ TEXT("Calque grille"), TEXT("threat grid show on"), TEXT("threat grid show off"), TEXT(""),
				SubsystemSwitch(&AHP_ThreatSubsystem::IsGridDebugDrawEnabled) },
		},
		{
			{ TEXT("Lire"),   TEXT("threat get") },
			{ TEXT("0"),      TEXT("threat set 0") },
			{ TEXT("25"),     TEXT("threat set 25") },
			{ TEXT("50"),     TEXT("threat set 50") },
			{ TEXT("100"),    TEXT("threat set 100") },
			{ TEXT("+10"),    TEXT("threat add 10") },
			{ TEXT("Ici"),    TEXT("threat here"), TEXT("Menace locale a la position du joueur") },
			{ TEXT("Detail"), TEXT("threat breakdown") },
		});

		Declare(TEXT("nests"), TEXT("Nids"),
		{
			{ TEXT("Arbitrage"), TEXT("nest director on"), TEXT("nest director off"),
				TEXT("Coupe : les nids n'attaquent plus qu'a la main"),
				FHP_PanelStateDelegate::CreateLambda([]()
				{
					UObject* Ctx = PanelContext();
					const AHP_NestDirector* D = Ctx ? AHP_NestDirector::Get(Ctx) : nullptr;
					return D && D->bEnabled;
				}) },
			{ TEXT("Accumulation"), TEXT("nest auto on"), TEXT("nest auto off"),
				TEXT("Fige les jauges pour tester un seuil"),
				// Drapeau STATIQUE de classe : pas de subsystem à résoudre, donc pas de contexte.
				FHP_PanelStateDelegate::CreateLambda([]() { return UHP_NestComponent::bAccumulationEnabled; }) },
			{ TEXT("Calque nids"), TEXT("nest debug show on"), TEXT("nest debug show off"), TEXT(""),
				SubsystemSwitch(&AHP_NestDirector::IsNestDebugDrawEnabled) },
			// ON = verrou ouvert, donc "nest gate off" (aucune phase requise). L'interrupteur parle
			// du RESULTAT vu du joueur — « les assauts passent-ils ? » — et pas du seuil interne :
			// un bouton "Verrou" allume quand rien ne part serait exactement le contresens qu'on
			// vient de corriger dans le HUD.
			{ TEXT("Assauts auto"), TEXT("nest gate off"), TEXT("nest gate on"),
				TEXT("Ouvre le verrou de phase : sans lui, rien ne part avant la phase 2"),
				SubsystemSwitch(&AHP_FaunaDirector::IsAssaultPhaseGateOpen) },
		},
		{
			{ TEXT("Poser un nid"), TEXT("nest spawn") },
			{ TEXT("Lister"),       TEXT("nest list") },
			{ TEXT("Lancer une wave"), TEXT("nest attack"), TEXT("Le nid le plus proche envoie sa fraction de jauge") },
			{ TEXT("Forcer"),       TEXT("nest force") },
			{ TEXT("Scan"),         TEXT("nest scan") },
			{ TEXT("Biome"),        TEXT("nest biome") },
			{ TEXT("Debloquer"),    TEXT("nest unlock") },
			{ TEXT("Tuer"),         TEXT("nest kill") },
			{ TEXT("Vider"),        TEXT("nest clear") },
		});

		Declare(TEXT("waves"), TEXT("Vagues"),
		{
			{ TEXT("Calque assauts"), TEXT("wave debug on"), TEXT("wave debug off"), TEXT(""),
				SubsystemSwitch(&AHP_FaunaDirector::IsAssaultDebugDrawEnabled) },
		},
		{
			{ TEXT("Lancer"), TEXT("wave spawn") },
			{ TEXT("Lister"), TEXT("wave list") },

			{ TEXT("Tuer"),   TEXT("wave kill") },
		});

		// Les six leviers de la faune, dans l'ordre où on les allume pour bisecter (voir le
		// commentaire de classe de AHP_FaunaDirector) : le maître d'abord, puis brique par brique.
		Declare(TEXT("fauna"), TEXT("Faune"),
		{
			{ TEXT("MAITRE (/hp)"), TEXT("hp on"), TEXT("hp off"),
				TEXT("Bascule les quatre leviers d'un coup — retenu en sauvegarde"),
				SubsystemSwitch(&AHP_FaunaDirector::IsMasterEnabled) },
			{ TEXT("Inventaire"), TEXT("fauna on"), TEXT("fauna off"),
				TEXT("Delegues + balayage des spawners. Eteint, le director ne fait RIEN"),
				SubsystemSwitch(&AHP_FaunaDirector::IsActive) },
			{ TEXT("Spawn vanilla"), TEXT("fauna vanilla on"), TEXT("fauna vanilla off"),
				TEXT("ON = le jeu spawne normalement ; OFF = le mod annule ses naissances"),
				SubsystemSwitch(&AHP_FaunaDirector::IsVanillaSpawnEnabled) },
			{ TEXT("Filet population"), TEXT("fauna pop on"), TEXT("fauna pop off"),
				TEXT("Force la population des spawners du jeu a zero"),
				SubsystemSwitch(&AHP_FaunaDirector::IsZeroingSpawnerPopulation) },
			{ TEXT("Groupes"), TEXT("fauna groups on"), TEXT("fauna groups off"),
				TEXT("Peuplement numerique + naissances lentes"),
				SubsystemSwitch(&AHP_FaunaDirector::IsPopulatingGroups) },
			{ TEXT("Fenetre"), TEXT("fauna window on"), TEXT("fauna window off"),
				TEXT("Instanciation, formes et re-absorption"),
				SubsystemSwitch(&AHP_FaunaDirector::IsWindowEnabled) },
			{ TEXT("Test boids"), TEXT("fauna steer"), TEXT("fauna steer off"),
				TEXT("Pilote les creatures bench 'noai' vers toi"),
				SubsystemSwitch(&AHP_FaunaDirector::IsSteerTestActive) },
			{ TEXT("Spawners x-ray"), TEXT("fauna xray on"), TEXT("fauna xray off"),
				TEXT("Mat magenta par groupe resident, visible A TRAVERS les murs (grottes comprises)"),
				SubsystemSwitch(&AHP_FaunaDirector::IsSpawnerXRayEnabled) },
		},
		{
			{ TEXT("Lister"),      TEXT("fauna list") },
			{ TEXT("Diag"),        TEXT("fauna diag") },
			{ TEXT("Sweep"),       TEXT("fauna sweep") },
			{ TEXT("Tuer 100 m"),  TEXT("fauna kill 100") },
			{ TEXT("Bench 100"),   TEXT("fauna bench 100") },
			{ TEXT("Bench noai"),  TEXT("fauna bench 100 30 noai"), TEXT("Sans controller : la volee du test de boids") },
		});

		Declare(TEXT("integrity"), TEXT("Integrite"), {},
		{
			{ TEXT("Reparer (vise)"), TEXT("repair"),           TEXT("Coute des kits de maintenance") },
			{ TEXT("Prix"),           TEXT("repair cost") },
			{ TEXT("Cheat (vise)"),   TEXT("repair cheat"),     TEXT("Gratuit") },
			{ TEXT("Cheat (tout)"),   TEXT("repair cheat all"), TEXT("Gratuit, toute la carte") },
			{ TEXT("Kit"),            TEXT("repair kit") },
		});

		Declare(TEXT("turrets"), TEXT("Tourelles"), {},
		{
			{ TEXT("Etat"),         TEXT("turret") },
			{ TEXT("Debloquer"),    TEXT("turret unlock") },
			{ TEXT("Munitions"),    TEXT("turret ammo 100") },
			{ TEXT("Stats"),        TEXT("turret stats") },
			{ TEXT("Off (toutes)"), TEXT("turret off all") },
			{ TEXT("Debug on"),     TEXT("turret set debug 1") },
			{ TEXT("Debug off"),    TEXT("turret set debug 0") },
		});

		Declare(TEXT("creatures"), TEXT("Creatures"), {},
		{
			{ TEXT("Hog"),       TEXT("spawn hog") },
			{ TEXT("Hog x5"),    TEXT("spawn hog 5") },
			{ TEXT("Runner"),    TEXT("spawn runner") },
			{ TEXT("Runner x5"), TEXT("spawn runner 5") },
		});

		Declare(TEXT("hud"), TEXT("HUD"),
		{
			{ TEXT("HUD de debug"), TEXT("hud on"), TEXT("hud off"),
				TEXT("Le meme contenu que ces onglets, en overlay permanent"),
				FHP_PanelStateDelegate::CreateLambda([]() { return FHP_DebugHud::IsShown(); }) },
		},
		{
			{ TEXT("Sections"), TEXT("hud list") },
			{ TEXT("Ping"),     TEXT("hp"), TEXT("Test du pipeline de commandes") },
		});
	}

	/**
	 * La fenêtre. Une SCompoundWidget et pas un simple arbre SNew : il faut un widget qui accepte
	 * le focus clavier pour que Échap ferme le panneau, et qui garde l'onglet actif et la dernière
	 * commande lancée.
	 */
	class SHP_DevPanelWidget : public SCompoundWidget
	{
	public:
		SLATE_BEGIN_ARGS(SHP_DevPanelWidget) {}
		SLATE_END_ARGS()

		void Construct(const FArguments& InArgs);

		// Le panneau prend le focus clavier à l'ouverture : c'est ce qui rend Échap possible.
		virtual bool SupportsKeyboardFocus() const override { return true; }
		virtual FReply OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent) override;

	private:
		TSharedRef<SWidget> BuildTabBar();
		TSharedRef<SWidget> BuildTabContent(const FHP_PanelTab& Tab);
		TSharedRef<SWidget> BuildSwitchRow(const TArray<FHP_PanelSwitch>& Switches);

		FReply OnTabClicked(int32 Index);
		FReply OnCommandClicked(FString CommandLine);
		FReply OnSwitchClicked(FHP_PanelSwitch Switch);
		FReply OnCloseClicked();

		TSharedPtr<SWidgetSwitcher> Switcher;
		int32 ActiveTab = 0;

		/** Dernière commande lancée, affichée en bas — le retour visuel qu'un clic a bien fait qqch. */
		FString StatusLine = TEXT("Pret. Les reponses des commandes s'affichent dans le chat.");
	};

	void SHP_DevPanelWidget::Construct(const FArguments& InArgs)
	{
		TSharedPtr<SVerticalBox> Root;

		// AddViewportWidgetContent pose le widget dans un slot PLEIN ÉCRAN : sans ce SVerticalBox
		// d'ancrage, le cadre s'étirerait sur tout l'écran au lieu de se coller en haut à gauche
		// (même montage que FHP_DebugHud).
		ChildSlot
		[
			SNew(SVerticalBox)
			// Le conteneur plein écran ne doit PAS capter les clics, sinon on ne pourrait plus rien
			// viser dans le jeu tant que le panneau est ouvert. SelfHitTestInvisible : lui non, ses
			// enfants oui. Effet de bord très pratique : on peut viser un bâtiment à la souris, puis
			// cliquer "Reparer (vise)".
			.Visibility(EVisibility::SelfHitTestInvisible)
			+ SVerticalBox::Slot()
			.AutoHeight()
			.HAlign(HAlign_Left)
			.Padding(PanelMargin)
			[
				SNew(SBox)
				.WidthOverride(PanelWidth)
				.HeightOverride(PanelHeight)
				[
					SNew(SBorder)
					.BorderBackgroundColor(ColBackground)
					.Padding(FMargin(2.f))
					[
						SAssignNew(Root, SVerticalBox)
					]
				]
			]
		];

		// --- Barre de titre --------------------------------------------------------------------
		Root->AddSlot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderBackgroundColor(ColHeader)
			.Padding(FMargin(12.f, 8.f))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot()
				.FillWidth(1.f)
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 13))
					.ColorAndOpacity(ColAccent)
					.Text(FText::FromString(TEXT("HOSTILE PLANET  —  panneau de dev")))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				.VAlign(VAlign_Center)
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Regular", 9))
					.ColorAndOpacity(ColDim)
					.Text(FText::FromString(TEXT("F7, Echap ou /panel pour fermer   ")))
				]
				+ SHorizontalBox::Slot()
				.AutoWidth()
				[
					SNew(SButton)
					.ButtonColorAndOpacity(ColTabIdle)
					.ContentPadding(FMargin(10.f, 2.f))
					.OnClicked(FOnClicked::CreateSP(this, &SHP_DevPanelWidget::OnCloseClicked))
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
						.ColorAndOpacity(ColText)
						.Text(FText::FromString(TEXT("X")))
					]
				]
			]
		];

		// --- Rangée d'onglets ------------------------------------------------------------------
		Root->AddSlot()
		.AutoHeight()
		.Padding(FMargin(6.f, 6.f, 6.f, 0.f))
		[
			BuildTabBar()
		];

		// --- Contenu de l'onglet actif ---------------------------------------------------------
		Root->AddSlot()
		.FillHeight(1.f)
		.Padding(FMargin(6.f, 6.f, 6.f, 6.f))
		[
			SAssignNew(Switcher, SWidgetSwitcher)
		];

		for (const FHP_PanelTab& Tab : GTabs)
		{
			Switcher->AddSlot()[ BuildTabContent(Tab) ];
		}

		// --- Barre de statut -------------------------------------------------------------------
		Root->AddSlot()
		.AutoHeight()
		[
			SNew(SBorder)
			.BorderBackgroundColor(ColHeader)
			.Padding(FMargin(12.f, 6.f))
			[
				SNew(STextBlock)
				.Font(FCoreStyle::GetDefaultFontStyle("Mono", 10))
				.ColorAndOpacity(ColDim)
				.Text_Lambda([this]() { return FText::FromString(StatusLine); })
			]
		];
	}

	TSharedRef<SWidget> SHP_DevPanelWidget::BuildTabBar()
	{
		// SWrapBox et pas SHorizontalBox : avec une dizaine d'onglets, une rangée unique finirait
		// par déborder de la fenêtre et les derniers onglets deviendraient inatteignables.
		TSharedRef<SWrapBox> Bar = SNew(SWrapBox).UseAllottedSize(true);

		for (int32 Index = 0; Index < GTabs.Num(); ++Index)
		{
			Bar->AddSlot()
			.Padding(FMargin(0.f, 0.f, 4.f, 4.f))
			[
				SNew(SButton)
				.ContentPadding(FMargin(14.f, 5.f))
				.ButtonColorAndOpacity_Lambda([this, Index]()
				{
					return (ActiveTab == Index) ? ColAccent : ColTabIdle;
				})
				.OnClicked(FOnClicked::CreateSP(this, &SHP_DevPanelWidget::OnTabClicked, Index))
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Bold", 11))
					.ColorAndOpacity_Lambda([this, Index]()
					{
						// Texte sombre sur l'onglet actif (fond orange), clair sur les autres.
						return (ActiveTab == Index) ? FLinearColor(0.05f, 0.05f, 0.07f) : ColText;
					})
					.Text(GTabs[Index].Title)
				]
			];
		}

		return Bar;
	}

	TSharedRef<SWidget> SHP_DevPanelWidget::BuildSwitchRow(const TArray<FHP_PanelSwitch>& Switches)
	{
		TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);

		for (const FHP_PanelSwitch& Switch : Switches)
		{
			// Copie capturée par les lambdas : le délégué d'état est copiable, et il interroge le
			// système à chaque appel — l'état affiché ne peut donc pas se périmer.
			const FHP_PanelSwitch Copy = Switch;

			const FString Tooltip = Copy.Tooltip.IsEmpty()
				? FString::Printf(TEXT("/%s  |  /%s"), *Copy.CommandOn,
					Copy.CommandOff.IsEmpty() ? *Copy.CommandOn : *Copy.CommandOff)
				: FString::Printf(TEXT("%s  (/%s)"), *Copy.Tooltip, *Copy.CommandOn);

			const auto ReadState = [Copy]() { return Copy.IsOn.IsBound() && Copy.IsOn.Execute(); };

			Row->AddSlot()
			.Padding(FMargin(0.f, 0.f, 5.f, 5.f))
			[
				SNew(SButton)
				.ContentPadding(FMargin(10.f, 5.f))
				.ButtonColorAndOpacity_Lambda([ReadState]()
				{
					return ReadState() ? ColSwitchOn : ColSwitchOff;
				})
				.ToolTipText(FText::FromString(Tooltip))
				.OnClicked(FOnClicked::CreateSP(this, &SHP_DevPanelWidget::OnSwitchClicked, Copy))
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity(ColText)
						.Text(FText::FromString(Copy.Label))
					]
					+ SHorizontalBox::Slot()
					.AutoWidth()
					.VAlign(VAlign_Center)
					[
						// L'état en toutes lettres, en plus de la couleur du fond : sur un panneau
						// translucide posé sur une usine, la teinte seule ne suffit pas.
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Bold", 10))
						.ColorAndOpacity_Lambda([ReadState]()
						{
							return ReadState() ? ColSwitchOnText : ColSwitchOffText;
						})
						.Text_Lambda([ReadState]()
						{
							return FText::FromString(ReadState() ? TEXT("  ON") : TEXT("  OFF"));
						})
					]
				]
			];
		}

		return Row;
	}

	TSharedRef<SWidget> SHP_DevPanelWidget::BuildTabContent(const FHP_PanelTab& Tab)
	{
		TSharedRef<SVerticalBox> Content = SNew(SVerticalBox);

		if (Tab.Switches.Num() > 0)
		{
			Content->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				BuildSwitchRow(Tab.Switches)
			];
		}

		if (Tab.Buttons.Num() > 0)
		{
			TSharedRef<SWrapBox> Row = SNew(SWrapBox).UseAllottedSize(true);

			for (const FHP_PanelButton& Button : Tab.Buttons)
			{
				const FString Tooltip = Button.Tooltip.IsEmpty()
					? FString::Printf(TEXT("/%s"), *Button.Command)
					: FString::Printf(TEXT("%s  (/%s)"), *Button.Tooltip, *Button.Command);

				Row->AddSlot()
				.Padding(FMargin(0.f, 0.f, 4.f, 4.f))
				[
					SNew(SButton)
					.ContentPadding(FMargin(10.f, 4.f))
					.ButtonColorAndOpacity(ColButton)
					.ToolTipText(FText::FromString(Tooltip))
					.OnClicked(FOnClicked::CreateSP(this, &SHP_DevPanelWidget::OnCommandClicked, Button.Command))
					[
						SNew(STextBlock)
						.Font(FCoreStyle::GetDefaultFontStyle("Regular", 10))
						.ColorAndOpacity(ColText)
						.Text(FText::FromString(Button.Label))
					]
				];
			}

			Content->AddSlot()
			.AutoHeight()
			.Padding(FMargin(0.f, 0.f, 0.f, 6.f))
			[
				Row
			];
		}

		// Le texte est un ATTRIBUT lié à une lambda : Slate le réévalue à chaque frame, donc
		// l'onglet ne peut pas afficher une valeur périmée — même principe que FHP_DebugHud, et
		// aucune invalidation à gérer quand une commande change l'état du jeu.
		//
		// On capture la CLÉ, pas le délégué : si le système se ré-enregistre (rechargement de
		// partie), l'onglet suit le nouvel acteur au lieu de pointer sur l'ancien.
		Content->AddSlot()
		.FillHeight(1.f)
		[
			SNew(SBorder)
			.BorderBackgroundColor(ColContent)
			.Padding(FMargin(10.f, 8.f))
			[
				SNew(SScrollBox)
				+ SScrollBox::Slot()
				[
					SNew(STextBlock)
					.Font(FCoreStyle::GetDefaultFontStyle("Mono", 11)) // chasse fixe : les colonnes s'alignent
					.ColorAndOpacity(ColText)
					.AutoWrapText(true)
					.Text_Lambda([Key = Tab.Key]() { return FHP_DevPanel::BuildTabText(Key); })
				]
			]
		];

		return Content;
	}

	FReply SHP_DevPanelWidget::OnTabClicked(int32 Index)
	{
		ActiveTab = Index;
		if (Switcher.IsValid())
		{
			Switcher->SetActiveWidgetIndex(Index);
		}
		return FReply::Handled();
	}

	FReply SHP_DevPanelWidget::OnCommandClicked(FString CommandLine)
	{
		FHP_DevPanel::RunCommand(CommandLine);
		StatusLine = FString::Printf(TEXT("> /%s"), *CommandLine);
		return FReply::Handled();
	}

	FReply SHP_DevPanelWidget::OnSwitchClicked(FHP_PanelSwitch Switch)
	{
		const bool bOn = Switch.IsOn.IsBound() && Switch.IsOn.Execute();

		// Une seule commande fournie = elle bascule d'elle-même (c'est le cas des sous-commandes
		// qui inversent leur drapeau quand on ne leur donne pas d'argument).
		const FString& Command = (bOn && !Switch.CommandOff.IsEmpty()) ? Switch.CommandOff : Switch.CommandOn;

		FHP_DevPanel::RunCommand(Command);

		// On n'écrit AUCUN état local : le switch se redessine depuis le système au prochain frame.
		// Si la commande a échoué, il reste dans sa position — c'est le comportement voulu.
		StatusLine = FString::Printf(TEXT("> /%s"), *Command);
		return FReply::Handled();
	}

	FReply SHP_DevPanelWidget::OnCloseClicked()
	{
		FHP_DevPanel::Show(nullptr, false);
		return FReply::Handled();
	}

	FReply SHP_DevPanelWidget::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
	{
		if (InKeyEvent.GetKey() == EKeys::Escape)
		{
			FHP_DevPanel::Show(nullptr, false);
			return FReply::Handled();
		}
		return FReply::Unhandled();
	}
}

void FHP_DevPanel::RegisterTab(const FHP_PanelTab& Tab)
{
	if (FHP_PanelTab* Existing = FindTab(Tab.Key))
	{
		// Ré-enregistrement (rechargement de partie) : on remplace le contenu en gardant la place,
		// sinon l'ordre des onglets danserait d'une partie à l'autre.
		*Existing = Tab;
		return;
	}

	GTabs.Add(Tab);
}

void FHP_DevPanel::UnregisterTab(FName Key)
{
	GTabs.RemoveAll([Key](const FHP_PanelTab& T) { return T.Key == Key; });
}

FText FHP_DevPanel::BuildTabText(FName Key)
{
	TArray<FString> Lines;

	const FHP_PanelTab* Tab = FindTab(Key);
	if (Tab && Tab->Lines.IsBound())
	{
		Tab->Lines.Execute(Lines);
	}
	else
	{
		// Cas courant : l'onglet affiche la section de HUD debug qui porte la même clé.
		FHP_DebugHud::BuildSectionLines(Key, Lines);
	}

	if (Lines.Num() == 0)
	{
		return FText::FromString(
			TEXT("(rien a afficher)\n\n")
			TEXT("Ce systeme n'expose pas encore de section de HUD debug, ou la partie n'est pas\n")
			TEXT("chargee. Les boutons ci-dessus fonctionnent quand meme : leurs reponses partent\n")
			TEXT("dans le chat.\n\n")
			TEXT("Pour remplir cet onglet, le systeme concerne appelle depuis son BeginPlay :\n")
			TEXT("    FHP_DebugHud::RegisterSection(TEXT(\"<cle>\"), ...);"));
	}

	return FText::FromString(FString::Join(Lines, TEXT("\n")));
}

void FHP_DevPanel::RunCommand(const FString& CommandLine)
{
	AFGPlayerController* PC = GPlayerController.Get();
	if (!PC)
	{
		UE_LOG(LogHPDevPanel, Warning, TEXT("Commande '%s' ignoree : pas de PlayerController local."), *CommandLine);
		return;
	}

	// Exactement le chemin du chat : SML route les commandes par ce RCO (RPC vers le serveur).
	// Passer par lui plutôt que d'appeler la commande en direct garde le comportement identique
	// en multi, et laisse les réponses arriver dans le chat comme d'habitude.
	USMLRemoteCallObject* RCO = PC->GetRemoteCallObjectOfClass<USMLRemoteCallObject>();
	if (!RCO)
	{
		UE_LOG(LogHPDevPanel, Warning, TEXT("Commande '%s' ignoree : RCO SML introuvable."), *CommandLine);
		return;
	}

	RCO->HandleChatCommand(CommandLine);
}

void FHP_DevPanel::Show(const UObject* WorldContext, bool bShow)
{
	if (!bShow)
	{
		Shutdown();
		return;
	}

	if (GShown || !GEngine || !GEngine->GameViewport)
	{
		return;
	}

	UWorld* World = WorldContext ? WorldContext->GetWorld() : nullptr;
	if (!World)
	{
		World = GEngine->GameViewport->GetWorld();
	}

	// GetFirstLocalPlayerController et pas GetPlayerController(0) : le panneau est un widget, il
	// n'a de sens que pour un joueur qui a un écran. Sur un serveur dédié, il n'y en a pas.
	AFGPlayerController* PC = Cast<AFGPlayerController>(GEngine->GetFirstLocalPlayerController(World));
	if (!PC)
	{
		UE_LOG(LogHPDevPanel, Warning, TEXT("Ouverture ignoree : pas de PlayerController local."));
		return;
	}
	GPlayerController = PC;

	EnsureDefaultTabs();

	TSharedRef<SHP_DevPanelWidget> Panel = SNew(SHP_DevPanelWidget);
	GPanelWidget = Panel;

	// ZOrder au-dessus du HUD de debug (1000), qui reste lisible derrière le panneau.
	GEngine->GameViewport->AddViewportWidgetContent(Panel, 1001);
	GShown = true;

	// Sans ça, la souris reste capturée par le jeu et aucun bouton n'est cliquable. GameAndUI (et
	// pas UIOnly) pour continuer à se déplacer et à viser pendant que le panneau est ouvert.
	PC->SetShowMouseCursor(true);
	FInputModeGameAndUI InputMode;
	InputMode.SetWidgetToFocus(Panel);
	InputMode.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
	InputMode.SetHideCursorDuringCapture(false);
	PC->SetInputMode(InputMode);
}

bool FHP_DevPanel::IsShown()
{
	return GShown;
}

void FHP_DevPanel::Shutdown()
{
	if (GPanelWidget.IsValid() && GEngine && GEngine->GameViewport)
	{
		GEngine->GameViewport->RemoveViewportWidgetContent(GPanelWidget.ToSharedRef());
	}
	GPanelWidget.Reset();

	// Rendre la souris au jeu, sinon on reste avec un curseur libre et plus moyen de tourner la
	// caméra — le panneau serait fermé mais le jeu resterait injouable.
	if (AFGPlayerController* PC = GPlayerController.Get())
	{
		PC->SetShowMouseCursor(false);
		PC->SetInputMode(FInputModeGameOnly());
	}
	GPlayerController.Reset();

	GShown = false;
}
