#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_PingCommand.generated.h"

/**
 * La commande racine du mod : /hp [sous-commande]
 *
 *   /hp              etat : mod charge, maitre faune, et les quatre leviers
 *   /hp on           allume TOUTE la faune d'un coup (inventaire + coupure du spawn vanilla +
 *                    peuplement + fenetre d'instanciation) — RETENU EN SAUVEGARDE : le maitre
 *                    se rearme seul au chargement, plus rien a retaper
 *   /hp off          eteint tout (re-absorption comprise) et rend le spawn au jeu
 *   /hp config       config du menu Mods vs valeurs reellement en vigueur, cote a cote
 *   /hp rifle        met le fusil de precision et ses munitions dans l'inventaire
 *   /hp rifle status diagnostic de l'arme equipee (etat, munitions, attache)
 *
 *   /hp rifle grip                  place l'arme DANS la main (offset X Y Z | rot P Y R) :
 *                                   la pose de main vient de AE_Rifle, calibree pour le
 *                                   fusil vanilla, pas pour notre poignee
 *   /hp rifle scope                 valeurs courantes du montage de la lunette
 *   /hp rifle scope offset X Y Z    deplace le montage (cm, relatif au mesh de l'arme)
 *   /hp rifle scope rot P Y R       oriente le montage (degres : pitch yaw roll)
 *   /hp rifle scope fov N           FOV en visee (degres ; zoom ressenti ~ 90/N)
 *   /hp rifle scope eye N           distance oeil-oculaire (cm, borne 12-60)
 *   /hp rifle scope tube N          change le mesh du corps de lunette (candidats
 *                                   vanilla : la geometrie n'est pas lisible depuis
 *                                   le disque, on essaie en jeu)
 *   /hp rifle scope in N            duree de l'epaule (s) — pose ET zoom ensemble
 *   /hp rifle scope out N           duree du retour en position de hanche (s)
 *   Reglage live « les cheats d'abord » : caler le montage visuellement en jeu
 *   sur l'arme EQUIPEE, noter les valeurs (/hp rifle scope), puis les figer dans
 *   les defauts C++ de AHP_PrecisionRifle.
 *
 * POURQUOI UN MAITRE — la convention « tout demarre eteint » reste vraie brique par brique
 * (c'est l'outil de bisection), mais quatre commandes par session etaient devenues le prix
 * de cette prudence. /hp on les bascule ensemble ; /fauna garde les leviers fins.
 *
 * IMPORTANT : c'est la SEULE commande qui doit s'appeler "hp". SML enregistre
 * le premier venu et ignore silencieusement les suivants
 * (AChatCommandSubsystem::RegisterCommand) : deux classes nommees "hp" et l'une
 * des deux disparait sans le moindre message d'erreur. Toute nouvelle feature
 * pilotee par /hp passe donc par une sous-commande ajoutee ici.
 *
 * Historiquement le "hello world" du mod (POC v0) : /hp sans argument repond toujours.
 */
UCLASS()
class HOSTILEPLANET_API AHP_PingCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_PingCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

private:
	/**
	 * /hp config : la config du menu Mods et les valeurs REELLEMENT en vigueur, cote a cote.
	 *
	 * C'est le seul moyen rapide de distinguer « la config n'a pas ete lue » de « une commande de
	 * chat a ecrase la valeur en cours de partie » — deux situations qui donnent le meme symptome.
	 */
	EExecutionStatus HandleConfig(UCommandSender* Sender);

	/** /hp rifle [status|scope ...] : donne le fusil de precision, ou pilote l'arme equipee. */
	EExecutionStatus HandleRifle(UCommandSender* Sender, const TArray<FString>& Arguments);

	/** /hp rifle scope ... : reglage live du montage de la lunette sur l'arme equipee. */
	EExecutionStatus HandleRifleScope(UCommandSender* Sender, const TArray<FString>& Arguments,
		class AFGCharacterPlayer* Player);
};
