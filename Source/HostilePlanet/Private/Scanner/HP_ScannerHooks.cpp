#include "Scanner/HP_ScannerHooks.h"

#include "Scanner/HP_ScannerRadar.h"

#include "Equipment/FGObjectScanner.h"
#include "Patching/NativeHookManager.h"

/**
 * Le radar à mobs se greffe sur le scanner d'objets du jeu plutôt que d'être un équipement de
 * plus : l'appareil existe déjà, avec son mesh en main, son menu de cibles et ses bips. Ce qui
 * nous manque est l'écran — et il est peint par un Blueprint du jeu
 * (`PaintScannerScreen` est un `BlueprintImplementableEvent`), donc hors d'atteinte du C++.
 *
 * D'où ce hook : on laisse le jeu faire son tick complet, puis on repeint sa render target.
 *
 * ⚠️ `SUBSCRIBE_UOBJECT_METHOD_AFTER` ET NON `SUBSCRIBE_METHOD` — `Tick` est virtuel. Le macro
 * UOBJECT passe le CDO en instance témoin pour retrouver l'entrée de vtable ; `SUBSCRIBE_METHOD`
 * sur un virtuel n'attrape pas les appels qui passent par la table. Même leçon que
 * `GetProductionCycleTime` dans HP_IntegrityHooks.cpp.
 *
 * ⚠️ HOOK *AFTER* — on ne veut pas pouvoir annuler le tick du scanner par accident. Un hook
 * « after » ne peut rien casser dans le jeu : au pire notre écran est faux, jamais son appareil.
 */
void HP_RegisterScannerHooks()
{
	// La doc SML est formelle : poser des hooks au temps de l'éditeur a un comportement
	// imprévisible et peut empêcher l'éditeur de s'ouvrir. `if (!WITH_EDITOR)` plutôt qu'un `#if` :
	// les erreurs de compilation restent visibles en build éditeur.
	if (!WITH_EDITOR)
	{
		SUBSCRIBE_UOBJECT_METHOD_AFTER(AFGObjectScanner, Tick,
			[](AFGObjectScanner* Self, float DeltaTime)
			{
				FHP_ScannerRadar::OnScannerTick(Self, DeltaTime);
			});
	}
}
