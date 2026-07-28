#include "HP_GameWorldModule.h"

#include "HP_PingCommand.h"
#include "HP_SpawnCommand.h"

UHP_GameWorldModule::UHP_GameWorldModule()
{
	// Marque ce module comme "root" -> SML le découvre et le charge tout seul pour ce mod.
	bRootModule = true;

	// Enregistre nos commandes de chat au chargement du monde de jeu.
	mChatCommands.Add(AHP_PingCommand::StaticClass());  // /hp  -> test pipeline
	mChatCommands.Add(AHP_SpawnCommand::StaticClass()); // /spawn -> POC créatures
}
