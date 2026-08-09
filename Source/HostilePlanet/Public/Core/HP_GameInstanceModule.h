#pragma once

#include "CoreMinimal.h"
#include "Module/GameInstanceModule.h"
#include "HP_GameInstanceModule.generated.h"

/**
 * Module racine « GameInstance » du mod, en C++.
 *
 * Pendant du HP_GameWorldModule, mais à l'échelle de la GameInstance : il vit dès le menu
 * principal, avant qu'une partie soit chargée. C'est ce qui lui permet de porter les deux
 * choses qu'un GameWorldModule ne peut pas porter :
 *
 *   - les hooks de widget (UHP_RepairPromptHookData, #45) ;
 *   - la configuration du mod (UHP_ModConfiguration) — SML n'accepte un enregistrement de
 *     config que depuis ici, via UGameInstanceModule::RegisterDefaultContent.
 *
 * Il ne peut y en avoir QU'UN par mod : SML ne retient qu'un module racine par type.
 */
UCLASS()
class HOSTILEPLANET_API UHP_GameInstanceModule : public UGameInstanceModule
{
	GENERATED_BODY()

public:
	UHP_GameInstanceModule();
};
