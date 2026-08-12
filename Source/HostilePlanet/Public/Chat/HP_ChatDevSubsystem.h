#pragma once

#include "CoreMinimal.h"
#include "Subsystems/GameInstanceSubsystem.h"
#include "HP_ChatDevSubsystem.generated.h"

class AFGPlayerController;
class FHP_ChatInputProcessor;

/** Un candidat d'autocomplétion : un chemin de commande, ses options restantes, sa description. */
struct FHP_ChatCommandCandidate
{
	/** Le chemin littéral, sans le "/" ("repair cheat"). C'est ce que Tab insère. */
	FString Name;

	/** La signature restante après le chemin ("[all]", "<n>", "<type> [nombre]"). Affichage seul. */
	FString Args;

	/** Description de la variante (le texte après " - " dans l'Usage). */
	FString Usage;

	bool operator==(const FHP_ChatCommandCandidate& Other) const { return Name == Other.Name; }
};

/**
 * Outil de DEV : donne au chat du jeu un confort "terminal".
 *
 *  - Historique des commandes envoyées, rappelable avec Haut / Bas (comme un shell).
 *  - Popup d'autocomplétion : taper "/" ouvre la liste des commandes ET de leurs sous-commandes
 *    littérales ("/repair cheat all"), dépliées depuis les chaînes Usage du registre SML vivant
 *    (zéro hardcode). Haut/Bas surligne, Tab complète, Échap ferme.
 *
 * Pourquoi un UGameInstanceSubsystem (et pas un Blueprint) : le jeu n'expose AUCUNE classe C++
 * pour le widget de saisie du chat (c'est un widget Blueprint piloté par le HUD). On contourne
 * ça entièrement en code via un IInputProcessor Slate (voir FHP_ChatInputProcessor) qui voit les
 * touches AVANT les widgets. Ce subsystem est le cerveau (données + logique) ; le processor n'est
 * que le capteur clavier. 100 % côté client, aucun asset binaire.
 *
 * Le subsystem est instancié automatiquement par le moteur avec la GameInstance : rien à
 * enregistrer dans UHP_GameWorldModule.
 */
UCLASS()
class HOSTILEPLANET_API UHP_ChatDevSubsystem : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	/** Raccourci d'accès depuis un contexte de monde (utilisé par la commande /hist). */
	static UHP_ChatDevSubsystem* Get(const UObject* WorldContext);

	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	// --- Historique ---------------------------------------------------------

	/** Du plus ancien (index 0) au plus récent (dernier). */
	const TArray<FString>& GetHistory() const { return History; }

	/** Ajoute un message envoyé à l'historique (ignore vide + doublon consécutif). */
	void RecordSentMessage(const FString& Message);

	/** Vide l'historique (commande /hist clear). */
	void ClearHistory();

	// --- Navigation dans l'historique (appelée par l'input processor) --------
	// Retournent true si OutText contient un texte à injecter dans la boîte de saisie.

	/** Haut : remonte vers les commandes plus anciennes. */
	bool NavigateOlder(const FString& CurrentText, FString& OutText);

	/** Bas : redescend vers les plus récentes, puis restaure le texte en cours. */
	bool NavigateNewer(const FString& CurrentText, FString& OutText);

	/** Sort du mode navigation (appelé quand un message est envoyé). */
	void ResetNavigation();

	// --- Popup d'autocomplétion (piloté par l'input processor) ---------------

	/**
	 * Appelé à CHAQUE frame par le Tick du processor : décide si le popup doit être visible et
	 * avec quel contenu, à partir du texte courant de la boîte de chat.
	 * @param bChatInputFocused  false = le chat n'a pas le focus (popup fermé).
	 * @param CurrentText        Texte courant de la boîte.
	 * @param InputTopLeftAbs    Coin haut-gauche de la boîte, en coordonnées absolues Slate.
	 */
	void TickCommandPopup(bool bChatInputFocused, const FString& CurrentText, const FVector2D& InputTopLeftAbs);

	bool IsCommandPopupOpen() const { return bPopupOpen; }

	/** Haut/Bas quand le popup est ouvert : déplace la sélection (avec bouclage). */
	void MoveCommandPopupSelection(int32 Delta);

	/** Nom de la commande surlignée. false si le popup est fermé. */
	bool GetCommandPopupSelected(FString& OutName) const;

	/** Échap : ferme le popup jusqu'à ce que le texte change (ou qu'un Tab le rouvre). */
	void DismissCommandPopup();

	/** Tab quand le popup a été fermé par Échap : le rouvre sur le texte courant. */
	void ReopenCommandPopup();

private:
	void OnPlayerControllerBegunPlay(AFGPlayerController* PC);
	void OnChatMessageEntered(const FString& Message, bool& bShouldSend);
	void EnsureInputProcessorRegistered();

	/** Candidats du registre SML dont le nom (ou un alias) commence par Token. Triés. */
	void GatherCommandCandidates(const FString& Token, TArray<FHP_ChatCommandCandidate>& Out) const;

	void CloseCommandPopup();

	/** Historique persistant en mémoire pour la session. */
	UPROPERTY()
	TArray<FString> History;

	/** INDEX_NONE = pas en navigation ; sinon position courante dans History. */
	int32 NavIndex = INDEX_NONE;

	/** Texte que le joueur tapait avant de commencer à naviguer (restauré en fin de descente). */
	FString PendingText;

	/** Dernier PlayerController local vu (pour résoudre le monde côté autocomplétion). */
	TWeakObjectPtr<AFGPlayerController> LocalPC;

	// --- État du popup d'autocomplétion --------------------------------------

	/** Candidats affichés, dans l'ordre du popup. */
	TArray<FHP_ChatCommandCandidate> PopupEntries;

	/** Index surligné dans PopupEntries. */
	int32 PopupSelected = 0;

	/** Token (texte après le "/") pour lequel PopupEntries a été calculé. */
	FString PopupToken;

	bool bPopupOpen = false;

	/** Échap : le popup reste fermé tant que le token n'a pas changé. */
	bool bPopupDismissed = false;
	FString PopupDismissedToken;

	FDelegateHandle PCBegunPlayHandle;
	TSharedPtr<FHP_ChatInputProcessor> InputProcessor;
	bool bProcessorRegistered = false;

	static constexpr int32 MaxHistory = 100;
};
