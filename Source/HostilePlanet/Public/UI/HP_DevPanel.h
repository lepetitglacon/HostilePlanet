#pragma once

#include "CoreMinimal.h"
#include "Debug/HP_DebugHud.h" // FHP_DebugSectionDelegate

/**
 * Panneau de dev du mod : une vraie fenêtre à onglets, avec du texte qui défile et des boutons
 * qui lancent les commandes de chat.
 *
 * POURQUOI PAS UMG / UN BLUEPRINT — même raison que pour FHP_DebugHud, dont ce panneau est le
 * grand frère cliquable : un `UUserWidget` suppose un asset Blueprint, donc l'éditeur, donc un
 * binaire qu'on ne peut pas relire. Ici tout est en C++, zéro asset, et un changement se teste
 * par un simple Ship + relance du jeu. Bonus non négligeable : on ne touche à aucun matériau du
 * jeu, donc on échappe aux stubs noirs du starter project qui rendent le designer UMG illisible.
 *
 * CE QUE ÇA DONNE À L'ÉCRAN
 *
 *     ┌─ HOSTILE PLANET — panneau de dev ───────────────────────────[X]─┐
 *     │ [Menace] [Nids] [Vagues] [Faune] [Intégrité] [Siège] [...]      │  <- onglets
 *     │ [Lire] [0] [25] [50] [100] [+10] [Ici] [Auto on] [Auto off]     │  <- boutons de commande
 *     │ ┌─────────────────────────────────────────────────────────────┐ │
 *     │ │ threat global = 42.0 / 100   (auto: on)                     │ │  <- texte live, scrollable
 *     │ │ ...                                                         │ │
 *     │ └─────────────────────────────────────────────────────────────┘ │
 *     │ > /threat set 50                                                │  <- dernière commande lancée
 *     └─────────────────────────────────────────────────────────────────┘
 *
 * D'OÙ VIENT LE TEXTE D'UN ONGLET — par défaut, de la section de HUD debug qui porte la MÊME clé.
 * Un système déjà branché sur `FHP_DebugHud::RegisterSection(TEXT("threat"), ...)` remplit donc
 * son onglet sans une ligne de plus. Un onglet peut aussi fournir son propre texte
 * (`FHP_PanelTab::Lines`) s'il veut afficher autre chose que sa section HUD.
 *
 * COMMENT ON L'ÉTEND — on n'édite pas ce fichier pour ajouter un onglet. Un système déclare le
 * sien depuis son BeginPlay :
 *
 *     FHP_PanelTab Tab;
 *     Tab.Key = TEXT("nests");
 *     Tab.Title = FText::FromString(TEXT("Nids"));
 *     Tab.Buttons.Add({ TEXT("Attaque !"), TEXT("nest attack") });
 *     FHP_DevPanel::RegisterTab(Tab);
 *
 * Les fournisseurs de texte sont appelés à CHAQUE frame de Slate, comme ceux du HUD : ils doivent
 * lire des valeurs déjà calculées, jamais recalculer quoi que ce soit.
 */

/**
 * Lecture de l'état courant d'un interrupteur. Appelée à CHAQUE frame, comme les fournisseurs de
 * texte : elle doit lire un booléen déjà calculé, jamais recalculer quoi que ce soit.
 */
DECLARE_DELEGATE_RetVal(bool, FHP_PanelStateDelegate);

/**
 * Un interrupteur : un levier on/off du mod, rendu comme un switch qui MONTRE son état.
 *
 * POURQUOI PAS DEUX BOUTONS « X on » / « X off » — deux boutons demandent au joueur de se souvenir
 * de l'état courant pour savoir lequel presser, et n'affichent jamais cet état. Un switch le lit.
 *
 * ⚠️ ET IL LIT LE VRAI ÉTAT DU SYSTÈME, pas un booléen local mis à jour au clic. La conséquence est
 * ce qui rend le switch honnête : si la commande échoue (subsystem absent, partie pas chargée), le
 * switch ne bouge pas — au lieu d'afficher un « ON » que rien ne soutient. C'est aussi ce qui le
 * garde juste quand l'état change ailleurs : `/hp off` en chat éteint six switches d'un coup.
 */
struct FHP_PanelSwitch
{
	/** Ce qui est écrit à gauche du switch ("Fenetre"). */
	FString Label;

	/** Commande lancée quand le switch est OFF et qu'on clique (sans le '/'). */
	FString CommandOn;

	/**
	 * Commande lancée quand il est ON. Vide = `CommandOn` sert dans les deux sens, pour les
	 * sous-commandes qui basculent d'elles-mêmes quand on ne leur donne pas d'argument.
	 */
	FString CommandOff;

	FString Tooltip;

	/** État courant. NON LIÉ = le switch s'affiche éteint et grisé : on ne devine pas un état. */
	FHP_PanelStateDelegate IsOn;
};

/** Un bouton d'onglet : un libellé, et la commande de chat qu'il lance. */
struct FHP_PanelButton
{
	/** Ce qui est écrit sur le bouton ("Attaque !"). */
	FString Label;

	/** Ligne de commande SANS le '/' initial ("nest attack"). */
	FString Command;

	/** Infobulle. Vide -> l'infobulle affiche la commande, ce qui est déjà le plus utile. */
	FString Tooltip;
};

/** Un onglet du panneau. */
struct FHP_PanelTab
{
	/** Identifie l'onglet, et sert de clé de section HUD pour le texte par défaut. */
	FName Key;

	/** Titre affiché sur le bouton d'onglet. */
	FText Title;

	/**
	 * Interrupteurs, affichés EN PREMIER. Séparés des boutons parce que ce sont deux gestes
	 * différents : un switch décrit un état qui dure, un bouton déclenche une action ponctuelle.
	 */
	TArray<FHP_PanelSwitch> Switches;

	/** Boutons de commande, affichés sous les interrupteurs. */
	TArray<FHP_PanelButton> Buttons;

	/**
	 * Fournisseur de texte optionnel. Non lié -> l'onglet affiche la section de HUD debug qui
	 * porte la même clé, ce qui est le cas courant.
	 */
	FHP_DebugSectionDelegate Lines;
};

class HOSTILEPLANET_API FHP_DevPanel
{
public:
	/** Déclare (ou remplace, à clé égale) un onglet. */
	static void RegisterTab(const FHP_PanelTab& Tab);

	/** Retire un onglet. À appeler dans l'EndPlay du système qui l'a posé. */
	static void UnregisterTab(FName Key);

	/**
	 * Affiche ou masque la fenêtre. À l'ouverture : libère le curseur et donne le focus clavier au
	 * panneau ; à la fermeture : rend la souris au jeu.
	 */
	static void Show(const UObject* WorldContext, bool bShow);

	static bool IsShown();

	/**
	 * Lance une commande de chat (sans le '/'), exactement par le même chemin que si elle avait été
	 * tapée dans le chat : le RCO de SML, donc un RPC vers le serveur. Marche en solo comme en
	 * multi, et les réponses de la commande s'affichent dans le chat comme d'habitude.
	 */
	static void RunCommand(const FString& CommandLine);

	/** Texte courant d'un onglet, recomposé à chaque frame par le widget. */
	static FText BuildTabText(FName Key);

	/** Retire le widget du viewport (fin de partie). */
	static void Shutdown();
};
