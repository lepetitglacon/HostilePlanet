#include "Fauna/HP_FaunaHooks.h"

#include "Fauna/HP_FaunaDirector.h"

#include "Creature/FGCreatureMovementComponent.h"
#include "Creature/FGCreatureSpawner.h"
#include "Patching/NativeHookManager.h"

#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"

#include <atomic>

DEFINE_LOG_CATEGORY_STATIC(LogHPFaunaHooks, Log, All);

/**
 * L'INTERRUPTEUR DE SECOURS. À passer à 0 si le jeu ne démarre plus.
 *
 * funchook refuse les fonctions dont le code compilé est trop court pour qu'on y insère un saut, et
 * cet échec est FATAL : le jeu ne se lance pas du tout. Rien dans le dépôt ne permet de le prévoir
 * — les corps des stubs SML sont vides, c'est la taille du binaire de Coffee Stain qui décide. Le
 * mod l'a déjà payé sur `AFGBuildableFactory::GetProductionCycleTime`.
 *
 * D'où ce drapeau plutôt qu'un commentaire à retrouver : le diagnostic « le jeu ne démarre plus »
 * arrive au pire moment, et la sortie doit tenir en un caractère + un rebuild.
 *
 * (Au 2026-08-07 : le jeu DÉMARRE avec les hooks posés — funchook les a acceptés. Le crash observé
 * était ailleurs, quelques secondes plus tard.)
 */
#define HP_FAUNA_ENABLE_SPAWN_HOOKS 1

/**
 * Hook anti-crash sur `UFGCreatureMovementComponent::OnMovementModeChanged`. Même sortie de
 * secours que ci-dessus : à passer à 0 si le jeu ne démarre plus après un Ship.
 */
#define HP_FAUNA_ENABLE_MOVEMENT_HOOK 1

namespace
{
	/**
	 * Le jeu peut-il faire naître ses créatures ? Lu à chaque appel intercepté, écrit depuis le chat
	 * (`/fauna vanilla`). VRAI par défaut : sans instruction contraire, on ne touche à rien.
	 *
	 * `std::atomic` parce qu'un hook natif est global au PROCESSUS : rien ne garantit que le spawn
	 * d'une créature parte toujours du thread de jeu, et un booléen nu écrit d'un côté et lu de
	 * l'autre est une course, même si en pratique elle passerait inaperçue.
	 */
	std::atomic<bool> GVanillaSpawnEnabled{true};

	/** Journalisé une seule fois : la preuve que le hook est POSÉ et ATTEINT, sans noyer le log. */
	std::atomic<bool> GLoggedFirstBlock{false};
}

void HP_SetVanillaSpawnEnabled(bool bEnabled)
{
	GVanillaSpawnEnabled.store(bEnabled);
}

namespace
{
	/** Corps commun aux deux points d'entrée : rien à faire tant que le vanilla est autorisé. */
	template <typename TScope>
	void HandleSpawnCall(TScope& Scope, AFGCreatureSpawner* Self, bool bSingle)
	{
		// LE CHEMIN PAR DÉFAUT S'ARRÊTE ICI, en une lecture atomique. Tout ce qui suit — retrouver
		// le monde, le subsystem manager, l'acteur director — ne se paie que quand on coupe
		// vraiment la faune du jeu.
		if (GVanillaSpawnEnabled.load())
		{
			return;
		}

		if (!GLoggedFirstBlock.exchange(true))
		{
			UE_LOG(LogHPFaunaHooks, Log, TEXT("[HP] Fauna: premier spawn vanilla intercepte et annule."));
		}

		// `Self` porte le contexte de monde : indispensable, un hook natif peut être appelé pour
		// n'importe quel monde (PIE, serveur).
		if (AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(Self))
		{
			Fauna->NotifyVanillaSpawnBlocked(bSingle);
		}

		// ⚠️ ON ANNULE MÊME SI LE DIRECTOR EST INTROUVABLE. La coupure a été demandée explicitement
		// par le joueur : laisser passer parce qu'on n'a pas trouvé le compteur donnerait une
		// coupure qui marche « la plupart du temps », c'est-à-dire le pire des deux mondes.
		Scope.Cancel();
	}
}

/**
 * Le mod reprend l'autorité sur la naissance des créatures (#67, #69).
 *
 * POURQUOI ANNULER PLUTÔT QUE NEUTRALISER — mettre `mNumberOfCreatures` à zéro (le filet, côté
 * director) laisse le jeu maître de la décision : il peut re-borner l'intervalle, le relire d'une
 * sauvegarde, ou changer de logique à une mise à jour. Annuler l'APPEL, lui, ne laisse aucune place
 * au doute : la fonction ne s'exécute pas. C'est une différence de nature, pas de degré — et c'est
 * la seule qui permette d'affirmer « aucune créature n'apparaît sans que le director l'ait décidé ».
 *
 * POURQUOI LES DEUX POINTS D'ENTRÉE — `SpawnCreatures()` peuple un spawner entier, mais rien ne
 * garantit que `SpawnSingleCreature()` ne soit pas appelée directement ailleurs (respawn différé,
 * remplacement d'une créature tuée). N'en couvrir qu'un laisserait un trou par lequel toute la
 * faune revient, et ce trou serait invisible : on ne verrait que « ça remarche parfois ».
 *
 * CE QUE ÇA NE TOUCHE PAS — les créatures que le mod fait naître lui-même (`/siege`, `/nest spawn`,
 * les vagues) passent par `SpawnActor`, jamais par le spawner du jeu. Elles sont donc intactes :
 * ce qui disparaît ici, c'est uniquement la faune ambiante décidée par Coffee Stain.
 */
void HP_RegisterFaunaHooks()
{
#if HP_FAUNA_ENABLE_SPAWN_HOOKS
	// Comme partout dans le mod : pas de hooks au temps de l'éditeur. La doc SML est formelle, le
	// comportement y est imprévisible et peut empêcher l'éditeur de s'ouvrir. `if (!WITH_EDITOR)`
	// plutôt qu'un `#if` pour que les erreurs de compilation restent visibles en build éditeur.
	if (!WITH_EDITOR)
	{
		SUBSCRIBE_METHOD(AFGCreatureSpawner::SpawnCreatures,
			[](auto& Scope, AFGCreatureSpawner* Self)
			{
				HandleSpawnCall(Scope, Self, /*bSingle=*/false);
			});

		SUBSCRIBE_METHOD(AFGCreatureSpawner::SpawnSingleCreature,
			[](auto& Scope, AFGCreatureSpawner* Self)
			{
				HandleSpawnCall(Scope, Self, /*bSingle=*/true);
			});
	}
#endif

#if HP_FAUNA_ENABLE_MOVEMENT_HOOK
	// LE CRASH DU 2026-08-07, PILE SYMBOLISÉE ET DÉSASSEMBLÉE : à chaque changement de mode de
	// mouvement (marcher -> tomber en quittant un rebord, atterrir...), le movement component des
	// créatures appelle `mCreatureController->OnCreatureMovementModeChanged` SANS test de nullité —
	// le jeu vérifie la créature, vérifie son rôle, mais jamais le controller, parce qu'une
	// créature vanilla en a toujours un. Les créatures du director n'en ont JAMAIS (c'est 87 % du
	// coût, #70) : le premier mob qui tombait d'un rebord tuait le jeu (~2 min 30 après /hp on).
	//
	// LE DÉTOUR NE PRIVE LE JEU DE RIEN : controller présent = l'original s'exécute à l'identique.
	// Sans controller, on refait NOUS-MÊMES l'appel au Super moteur — la comptabilité de mouvement
	// (atterrissage, état de chute) doit tourner — et on ne saute que la notification fautive.
	if (!WITH_EDITOR)
	{
		SUBSCRIBE_METHOD_VIRTUAL(UFGCreatureMovementComponent::OnMovementModeChanged,
			GetDefault<UFGCreatureMovementComponent>(),
			[](auto& Scope, UFGCreatureMovementComponent* Self, EMovementMode PreviousMovementMode, uint8 PreviousCustomMode)
			{
				const ACharacter* Character = Self ? Self->GetCharacterOwner() : nullptr;
				if (!Character || Character->GetController() != nullptr)
				{
					return; // chemin vanilla : on n'existe pas
				}

				Scope.Cancel();
				// Appel QUALIFIÉ = dispatch statique vers l'implémentation MOTEUR : pas de
				// récursion possible dans le hook (qui patche l'implémentation du jeu, pas celle
				// du moteur). Le static_cast vers la struct dérivée est le tour de passe-passe
				// habituel pour atteindre un membre protected — l'objet n'est jamais de ce type,
				// mais aucun membre n'est ajouté et l'accès est purement une règle de compilation.
				struct FHP_MovementSuperCaller : public UCharacterMovementComponent
				{
					void CallEngineOnMovementModeChanged(EMovementMode InPreviousMode, uint8 InPreviousCustomMode)
					{
						UCharacterMovementComponent::OnMovementModeChanged(InPreviousMode, InPreviousCustomMode);
					}
				};
				static_cast<FHP_MovementSuperCaller*>(static_cast<UCharacterMovementComponent*>(Self))
					->CallEngineOnMovementModeChanged(PreviousMovementMode, PreviousCustomMode);
			});
	}
#endif
}
