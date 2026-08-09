#pragma once

#include "CoreMinimal.h"
#include "Command/ChatCommandInstance.h"
#include "HP_FaunaCommand.generated.h"

class UCommandSender;

/**
 * Cheats du director de faune (#67, #69).
 *
 * À QUOI SERT TOUT ÇA, EN UNE PHRASE : le mod veut décider seul quelles créatures existent sur la
 * planète. Première étape (#69) : empêcher le JEU d'en faire naître. Ces commandes servent à
 * l'allumer, à vérifier que ça marche, et à faire le vide pour pouvoir l'observer.
 *
 *   /fauna bench <n> [r_m] [retraits...]
 *                            fait naitre n creatures autour de toi, pour MESURER ce qu'elles coutent.
 *                            retraits COMBINABLES : noai | nomove | noanim | nocollision | notick,
 *                            plus le raccourci `static` (tout). Ex : `noanim` seul garde l'IA et le
 *                            navmesh — mille mobs qui se deplacent vraiment, mais n'animent pas.
 *   /fauna kill [rayon_m]    DÉTRUIT les creatures hostiles chargees (rayon en metres, sinon toutes)
 *   /fauna loot clean [rayon_m]
 *                            DETRUIT le butin au sol (carcasses, objets laches — pas le contenu
 *                            place par la carte) ET vide le butin des mobs hostiles, instances
 *                            chargees + especes (CDO) : plus de drop jusqu'au redemarrage du jeu
 *   /fauna vanilla on|off    ON = le jeu spawne normalement (defaut) ; OFF = le mod coupe ses naissances
 *   /fauna list              etat : actif/inerte, spawners connus, naissances annulees
 *   /fauna groups            les groupes du director : effectifs, especes, roles (#72)
 *   /fauna groups on|off     allume le peuplement numerique : un groupe resident par spawner
 *                            hostile connu, rempli de mobs en RAM ; naissances lentes vers la cible
 *   /fauna groups cull <n>   retire n records — prouve la perte, puis on OBSERVE la repopulation
 *   /fauna window [on|off]   la fenetre d'instanciation (#73), trois paliers : < 100 m = VANILLA
 *                            (possede par l'IA du jeu, attaque), 100-250 m = VISUAL (dessine, en
 *                            boids, sans controller), au-dela = numerique. Le tout sous budget
 *                            (ms) ; s'eloigner re-absorbe. Sans argument : etat, formes, cout
 *   /fauna steer [off]       pilote les creatures `bench noai` vers TOI, en boids (#76) — la
 *                            preuve que des creatures sans controller avancent en formation
 *   /fauna nocollide [on|off] LE TEST DE #83 : coupe la collision mob<->mob (ils se traversent,
 *                            les tirs les touchent toujours ; les boids gerent deja l'espacement).
 *                            Sans argument : etat + taille/densite du troupeau + cadavres.
 *                            A basculer EN PLEIN COMBAT — la frame repond dans la seconde.
 *   /fauna corpses [<s>|off|clean]
 *                            les cadavres restent des acteurs (jusqu'a ~337 mesures au banc,
 *                            ~400 us piece) : duree de vie custom, retour au jeu, ou effacement
 *   /fauna directmove [on|off]
 *                            LE correctif de #83 (actif par defaut) : les mobs `Visual` sont POSES
 *                            par le director (SetActorLocation sans sweep, sol trace a 1 Hz) au
 *                            lieu de passer par le CharacterMovementComponent. `off` rend le
 *                            comportement d'origine — c'est l'A/B qui chiffre le gain
 *   /fauna budget [<ms> | visual <ms> | vanilla <ms> | auto | reset]
 *                            l'enveloppe qui decide COMBIEN de mobs se materialisent. Sans
 *                            argument : ce que le budget croit payer, ce qu'il paie VRAIMENT, et
 *                            le plafond qui en decoule. `auto` recale le cout Visual sur la mesure
 *                            — la reponse au piege de #83 (un budget devine ment tot ou tard).
 *                            ⚠️ Ce reglage FIXE LA TAILLE DES HORDES : plafond = budget / cout.
 *   /fauna anim [on|off]     rend l'animation aux mobs `Visual` — et RIEN d'autre (ni controller,
 *                            ni CharacterMovement, ni collision). A l'ecran seulement. C'est ce
 *                            qu'on peut racheter avec la place liberee par la purge des cadavres,
 *                            et le levier qui permet d'en CHIFFRER le prix.
 *   /fauna on | off          allume l'inventaire des spawners (delegues + balayage 5 s)
 *   /fauna sweep             UN balayage d'inventaire, tout de suite
 *   /fauna pop [on|off]      filet : met la population des spawners a 0 (secondaire, voir #69)
 *   /fauna diag              teste toute la chaine, lignes fautives marquees « <-- CAUSE »
 *
 * ⚠️ `vanilla` EST NOMMÉ D'APRÈS CE QU'IL AUTORISE, PAS CE QU'IL EMPÊCHE. `on` = comportement du jeu
 * intact ; `off` = le mod prend la main et annule les naissances. Le premier jet faisait l'inverse
 * (`on` coupait la faune), ce qui se lisait à contresens à chaque fois.
 *
 * L'ORDRE D'USAGE NORMAL est : `/fauna vanilla off` (on coupe les naissances), puis `/fauna kill`
 * (on efface ce qui existe déjà), puis on va se promener et on regarde si quelque chose revient.
 * `/fauna list` compte les naissances annulées — c'est la preuve que ça mord.
 *
 * ⚠️ `kill` ET `vanilla` SONT DEUX CHOSES DIFFÉRENTES, et c'est la confusion à éviter : couper les
 * naissances ne tue personne. Sans `kill`, la faune déjà présente reste en place et on croit que la
 * coupure ne marche pas.
 *
 * ⚠️ TOUT DÉMARRE ÉTEINT, ET C'EST L'OUTIL DE BISECTION (2026-08-07). Le premier jet s'allumait tout
 * seul au chargement et plantait le jeu ~5 s plus tard, dans notre code : impossible à situer depuis
 * une pile sans symboles, et chaque hypothèse coûtait un Ship complet. En allumant brique par brique
 * depuis le chat, la commande qui plante DÉSIGNE le coupable — et `/fauna sweep` isole le balayage
 * du reste, puisque c'est lui que la pile accusait.
 *
 * POURQUOI DES LEVIERS SÉPARÉS APRÈS ÇA — même une fois le crash réglé, ils restent utiles : les
 * trois allumés d'emblée, « plus rien n'apparaît » ne dit pas LEQUEL des mécanismes a fait le
 * travail, et on traînerait ce doute jusqu'à la première fois où l'un des deux casse.
 */
UCLASS()
class HOSTILEPLANET_API AHP_FaunaCommand : public AChatCommandInstance
{
	GENERATED_BODY()

public:
	AHP_FaunaCommand();

	virtual EExecutionStatus ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label) override;

private:
	EExecutionStatus HandleList(UCommandSender* Sender);
	EExecutionStatus HandleGroups(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleWindow(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleSteer(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleActive(UCommandSender* Sender, bool bActive);
	EExecutionStatus HandleSweep(UCommandSender* Sender);
	EExecutionStatus HandleNoCollide(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleCorpses(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleDirectMove(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleBudget(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleAnim(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleXRay(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleKill(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleLoot(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleBench(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleVanilla(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandlePop(UCommandSender* Sender, const TArray<FString>& Arguments);
	EExecutionStatus HandleDiag(UCommandSender* Sender);
};
