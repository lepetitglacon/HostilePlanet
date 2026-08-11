#include "Core/HP_PingCommand.h"

#include "Core/HP_ModConfiguration.h"
#include "Fauna/HP_FaunaDirector.h"
#include "Integrity/HP_IntegritySubsystem.h"
#include "Nests/HP_NestComponent.h"
#include "Threat/HP_ThreatSubsystem.h"
#include "Turrets/HP_TurretComponent.h"
#include "Weapons/HP_PrecisionRifle.h"
#include "Weapons/HP_PrecisionRifleAmmo.h"

#include "Command/CommandSender.h"
#include "Equipment/FGEquipment.h"
#include "FGCharacterPlayer.h"
#include "FGPlayerController.h"

namespace
{
	/** Retrouve le fusil de precision actuellement equipe par le joueur (ou nullptr). */
	AHP_PrecisionRifle* FindEquippedRifle(AFGCharacterPlayer* Player)
	{
		for (AFGEquipment* Equipment : Player->GetActiveEquipments())
		{
			if (AHP_PrecisionRifle* Rifle = Cast<AHP_PrecisionRifle>(Equipment))
			{
				return Rifle;
			}
		}
		return nullptr;
	}

	/** Atof « strict » : IsNumeric d'abord, pour un message d'erreur clair au lieu
	 *  d'un 0.0 silencieux sur une faute de frappe. */
	bool ParseFloatArg(const FString& Text, float& OutValue)
	{
		if (!Text.IsNumeric())
		{
			return false;
		}
		OutValue = FCString::Atof(*Text);
		return true;
	}
}

AHP_PingCommand::AHP_PingCommand()
{
	CommandName = TEXT("hp");
	Usage = FText::FromString(TEXT("/hp [on|off|rifle|config] - etat du mod ; on|off allume/eteint TOUTE la faune ; rifle donne le fusil de precision (rifle scope : reglage de la lunette) ; config compare la config du menu Mods aux valeurs en vigueur"));
	MinNumberOfArguments = 0;
	bOnlyUsableByPlayer = false;
}

EExecutionStatus AHP_PingCommand::ExecuteCommand_Implementation(UCommandSender* Sender, const TArray<FString>& Arguments, const FString& Label)
{
	AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this);

	if (Arguments.Num() >= 1)
	{
		const FString Action = Arguments[0].ToLower();
		if (Action == TEXT("on") || Action == TEXT("off"))
		{
			if (!Fauna)
			{
				Sender->SendChatMessage(TEXT("Director de faune introuvable."), FLinearColor::Red);
				return EExecutionStatus::UNCOMPLETED;
			}

			const bool bOn = (Action == TEXT("on"));

			// Le message part AVANT l'action, comme partout : si l'allumage plante, le chat aura
			// montre qu'on en est la.
			Sender->SendChatMessage(
				bOn ? TEXT("Allumage de toute la faune (inventaire + coupure vanilla + peuplement + fenetre)...")
					: TEXT("Extinction de toute la faune (re-absorption, spawn rendu au jeu)..."),
				FLinearColor::Yellow);

			Fauna->SetMasterEnabled(bOn);

			if (bOn)
			{
				Sender->SendChatMessage(FString::Printf(
					TEXT("Faune ON : %d groupes, %d mobs. Retenu en sauvegarde — plus besoin de le retaper apres un chargement."),
					Fauna->GetGroupCount(), Fauna->GetTotalMobCount()), FLinearColor::Green);
			}
			else
			{
				Sender->SendChatMessage(
					TEXT("Faune OFF : tout est redevenu numerique, le jeu spawne a nouveau. Retenu en sauvegarde."),
					FLinearColor::Green);
			}
			return EExecutionStatus::COMPLETED;
		}

		if (Action == TEXT("rifle"))
		{
			return HandleRifle(Sender, Arguments);
		}

		if (Action == TEXT("config"))
		{
			return HandleConfig(Sender);
		}

		Sender->SendChatMessage(TEXT("Usage : /hp [on|off|rifle|config]"), FLinearColor::Yellow);
		return EExecutionStatus::BAD_ARGUMENTS;
	}

	// Sans argument : le ping historique, plus l'etat du maitre et des quatre leviers — c'est la
	// reponse a « pourquoi il ne se passe rien ? » sans avoir a connaitre /fauna.
	Sender->SendChatMessage(TEXT("Hostile Planet charge."), FLinearColor::Green);
	if (Fauna)
	{
		Sender->SendChatMessage(FString::Printf(
			TEXT("maitre faune : %s — inventaire %s, vanilla %s, peuplement %s, fenetre %s"),
			Fauna->IsMasterEnabled() ? TEXT("ON") : TEXT("OFF (/hp on)"),
			Fauna->IsActive() ? TEXT("on") : TEXT("off"),
			Fauna->IsVanillaSpawnEnabled() ? TEXT("libre") : TEXT("coupe"),
			Fauna->IsPopulatingGroups() ? TEXT("on") : TEXT("off"),
			Fauna->IsWindowEnabled() ? TEXT("on") : TEXT("off")), FLinearColor::White);
	}
	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_PingCommand::HandleConfig(UCommandSender* Sender)
{
	FHP_Config Config;
	if (!UHP_ModConfiguration::Read(this, Config))
	{
		Sender->SendChatMessage(
			TEXT("Config illisible — voir le log (LogHPConfig) : le mod tourne sur ses valeurs par defaut."),
			FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// Deux colonnes : ce que dit la CONFIG, et ce qui tourne VRAIMENT. Elles divergent des qu'une
	// commande de chat a change une valeur en cours de partie — c'est exactement ce qu'on veut
	// pouvoir distinguer de « la config n'a pas ete lue ».
	auto Line = [Sender](const TCHAR* Name, float ConfigValue, float RuntimeValue)
	{
		const bool bSame = FMath::IsNearlyEqual(ConfigValue, RuntimeValue, 0.001f);
		Sender->SendChatMessage(
			FString::Printf(TEXT("  %-28s config %-9.3f runtime %-9.3f%s"),
				Name, ConfigValue, RuntimeValue, bSame ? TEXT("") : TEXT("  <-- override")),
			bSame ? FLinearColor::White : FLinearColor::Yellow);
	};

	Sender->SendChatMessage(TEXT("--- config Hostile Planet (menu Mods) ---"), FLinearColor::Green);

	if (const AHP_ThreatSubsystem* Threat = AHP_ThreatSubsystem::Get(this))
	{
		Sender->SendChatMessage(TEXT("[Menace]"), FLinearColor::Gray);
		Line(TEXT("MaxThreat"), Config.Threat.MaxThreat, Threat->MaxThreat);
		Line(TEXT("ThreatRiseRate"), Config.Threat.ThreatRiseRate, Threat->ThreatRiseRate);
		Line(TEXT("ThreatFallRate"), Config.Threat.ThreatFallRate, Threat->ThreatFallRate);
		Line(TEXT("WeightBuildings"), Config.Threat.WeightBuildings, Threat->WeightBuildings);
		Line(TEXT("WeightPowerMW"), Config.Threat.WeightPowerMW, Threat->WeightPowerMW);
		Line(TEXT("WeightPlaytimeHours"), Config.Threat.WeightPlaytimeHours, Threat->WeightPlaytimeHours);
	}

	if (const AHP_FaunaDirector* Fauna = AHP_FaunaDirector::Get(this))
	{
		Sender->SendChatMessage(TEXT("[Faune + Performance]"), FLinearColor::Gray);
		Line(TEXT("AssaultCooldownSeconds"), Config.Fauna.AssaultCooldownSeconds, Fauna->AssaultCooldownSeconds);
		Line(TEXT("MaxActiveAssaults"), Config.Fauna.MaxActiveAssaults, Fauna->MaxActiveAssaults);
		Line(TEXT("MaxNestsPerWave"), Config.Fauna.MaxNestsPerWave, Fauna->MaxNestsPerWave);
		Line(TEXT("AbstractDamagePerCreature"), Config.Fauna.AbstractDamagePerCreaturePerSecond, Fauna->AbstractDamagePerCreaturePerSecond);
		Line(TEXT("MinGamePhaseForAssaults"), Config.Fauna.MinGamePhaseForAssaults, Fauna->MinGamePhaseForAssaults);
		Line(TEXT("AssaultSpeed"), Config.Fauna.AssaultSpeed, Fauna->AssaultSpeed);
		Line(TEXT("FrameBudgetMs"), Config.Performance.FrameBudgetMs, Fauna->FrameBudgetMs);
		Line(TEXT("SpawnsPerFrame"), Config.Performance.SpawnsPerFrame, Fauna->SpawnsPerFrame);
		Line(TEXT("InstantiateDistance"), Config.Performance.InstantiateDistance, Fauna->InstantiateDistance);
		Line(TEXT("VanillaDistance"), Config.Performance.VanillaDistance, Fauna->VanillaDistance);
	}

	if (const AHP_IntegritySubsystem* Integrity = AHP_IntegritySubsystem::Get(this))
	{
		Sender->SendChatMessage(TEXT("[Integrite]"), FLinearColor::Gray);
		Line(TEXT("VfxVisibleDistance"), Config.Performance.VfxVisibleDistance, Integrity->VfxVisibleDistance);
		Line(TEXT("VfxMaxSimultaneous"), Config.Performance.VfxMaxSimultaneous, Integrity->VfxMaxSimultaneous);
	}

	// Nids et tourelles : réglages PAR INSTANCE. On montre la valeur de config, et celle du premier
	// exemplaire trouvé — s'il n'y en a aucun de chargé, il n'y a rien à comparer.
	Sender->SendChatMessage(TEXT("[Nids] (1er nid charge)"), FLinearColor::Gray);
	const UHP_NestComponent* Nest = nullptr;
	for (const TWeakObjectPtr<UHP_NestComponent>& Weak : UHP_NestComponent::GetAll())
	{
		if (Weak.IsValid()) { Nest = Weak.Get(); break; }
	}
	if (Nest)
	{
		Line(TEXT("StrengthPerSecond"), Config.Nests.StrengthPerSecond, Nest->StrengthPerSecond);
		Line(TEXT("StrengthPerThreatPerSecond"), Config.Nests.StrengthPerThreatPerSecond, Nest->StrengthPerThreatPerSecond);
		Line(TEXT("AttackThreshold"), Config.Nests.AttackThreshold, Nest->AttackThreshold);
		Line(TEXT("MaxCreaturesPerAssault"), Config.Nests.MaxCreaturesPerAssault, Nest->MaxCreaturesPerAssault);
		Line(TEXT("TerritoryRadius"), Config.Nests.TerritoryRadius, Nest->TerritoryRadius);
	}
	else
	{
		Sender->SendChatMessage(TEXT("  aucun nid charge"), FLinearColor::White);
	}

	Sender->SendChatMessage(TEXT("[Tourelles] (1re tourelle chargee)"), FLinearColor::Gray);
	const TArray<UHP_TurretComponent*> Turrets = UHP_TurretComponent::GetAllTurrets();
	if (Turrets.Num() > 0 && Turrets[0])
	{
		Line(TEXT("Damage"), Config.Turrets.Damage, Turrets[0]->Damage);
		Line(TEXT("Range"), Config.Turrets.Range, Turrets[0]->Range);
		Line(TEXT("FireInterval"), Config.Turrets.FireInterval, Turrets[0]->FireInterval);
	}
	else
	{
		Sender->SendChatMessage(TEXT("  aucune tourelle chargee"), FLinearColor::White);
	}

	Sender->SendChatMessage(
		TEXT("La config est lue au CHARGEMENT du monde : la modifier en jeu ne bouge rien avant un rechargement."),
		FLinearColor::White);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_PingCommand::HandleRifle(UCommandSender* Sender, const TArray<FString>& Arguments)
{
	AFGPlayerController* PlayerController = Sender->GetPlayer();
	if (!PlayerController)
	{
		Sender->SendChatMessage(TEXT("Cette sous-commande doit etre lancee par un joueur."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	AFGCharacterPlayer* Player = Cast<AFGCharacterPlayer>(PlayerController->GetControlledCharacter());
	if (!Player)
	{
		Sender->SendChatMessage(TEXT("Tu dois etre a pied pour recevoir une arme."), FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /hp rifle scope ... : reglage live du montage de la lunette.
	if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("scope"), ESearchCase::IgnoreCase))
	{
		return HandleRifleScope(Sender, Arguments, Player);
	}

	// /hp rifle recoil [pitch|yaw|time|shake N] : reglage du recul et de la
	// secousse. Reglage de RESSENTI, donc a tatonner en jeu.
	if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("recoil"), ESearchCase::IgnoreCase))
	{
		AHP_PrecisionRifle* Rifle = FindEquippedRifle(Player);
		if (!Rifle)
		{
			Sender->SendChatMessage(
				TEXT("Aucun fusil de precision equipe (glisse-le dans un slot de main)."),
				FLinearColor::Yellow);
			return EExecutionStatus::UNCOMPLETED;
		}

		if (Arguments.Num() >= 4)
		{
			const FString What = Arguments[2].ToLower();
			float V = 0.0f;
			if (!ParseFloatArg(Arguments[3], V))
			{
				Sender->SendChatMessage(TEXT("Valeur invalide : un nombre attendu."), FLinearColor::Red);
				return EExecutionStatus::BAD_ARGUMENTS;
			}

			if      (What == TEXT("pitch")) { Rifle->SetRecoilPitch(V); }
			else if (What == TEXT("yaw"))   { Rifle->SetRecoilYaw(V); }
			else if (What == TEXT("time"))  { Rifle->SetRecoilDuration(V); }
			else if (What == TEXT("shake")) { Rifle->SetRecoilShake(V); }
			else
			{
				Sender->SendChatMessage(
					TEXT("Usage : /hp rifle recoil [pitch|yaw|time|shake] N"), FLinearColor::Yellow);
				return EExecutionStatus::BAD_ARGUMENTS;
			}
		}

		Sender->SendChatMessage(FString::Printf(
			TEXT("recoil: pitch %.2f deg | yaw %.2f deg | time %.2f s | shake %.2f deg"),
			Rifle->GetRecoilPitch(), Rifle->GetRecoilYaw(),
			Rifle->GetRecoilDuration(), Rifle->GetRecoilShake()), FLinearColor::Green);
		Sender->SendChatMessage(
			TEXT("Reglage : /hp rifle recoil [pitch|yaw|time|shake] N"), FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	// /hp rifle grip [offset X Y Z | rot P Y R] : place l'arme DANS la main.
	// La pose de main vient de AE_Rifle, calibree pour le fusil vanilla ; notre
	// mesh a sa propre poignee, donc on cale a l'oeil en jeu.
	if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("grip"), ESearchCase::IgnoreCase))
	{
		AHP_PrecisionRifle* Rifle = FindEquippedRifle(Player);
		if (!Rifle)
		{
			Sender->SendChatMessage(
				TEXT("Aucun fusil de precision equipe (glisse-le dans un slot de main)."),
				FLinearColor::Yellow);
			return EExecutionStatus::UNCOMPLETED;
		}

		if (Arguments.Num() == 2)
		{
			const FVector O = Rifle->GetGripOffset();
			const FRotator R = Rifle->GetGripRotation();
			Sender->SendChatMessage(FString::Printf(
				TEXT("grip: offset %.1f %.1f %.1f (cm) | rot %.1f %.1f %.1f (deg)"),
				O.X, O.Y, O.Z, R.Pitch, R.Yaw, R.Roll), FLinearColor::White);
			Sender->SendChatMessage(
				TEXT("Reglage : /hp rifle grip offset X Y Z | /hp rifle grip rot P Y R"),
				FLinearColor::White);
			return EExecutionStatus::COMPLETED;
		}

		const FString What = Arguments[2].ToLower();
		if ((What != TEXT("offset") && What != TEXT("rot")) || Arguments.Num() < 6)
		{
			Sender->SendChatMessage(
				TEXT("Usage : /hp rifle grip offset X Y Z | /hp rifle grip rot P Y R"),
				FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		float A = 0.0f, B = 0.0f, C = 0.0f;
		if (!ParseFloatArg(Arguments[3], A) || !ParseFloatArg(Arguments[4], B) || !ParseFloatArg(Arguments[5], C))
		{
			Sender->SendChatMessage(
				TEXT("Valeurs invalides : trois nombres attendus (ex : 0 -2.5 1)."), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		if (What == TEXT("offset"))
		{
			Rifle->SetGripOffset(FVector(A, B, C));
			Sender->SendChatMessage(FString::Printf(
				TEXT("grip offset -> %.1f %.1f %.1f (cm)"), A, B, C), FLinearColor::Green);
		}
		else
		{
			Rifle->SetGripRotation(FRotator(A, B, C));
			Sender->SendChatMessage(FString::Printf(
				TEXT("grip rot -> pitch %.1f yaw %.1f roll %.1f (deg)"), A, B, C), FLinearColor::Green);
		}
		return EExecutionStatus::COMPLETED;
	}

	// /hp rifle status : diagnostic. Sert a savoir POURQUOI le tir ne part pas,
	// plutot que de deviner : CanFire() echoue en silence, sans le moindre log.
	if (Arguments.Num() >= 2 && Arguments[1].Equals(TEXT("status"), ESearchCase::IgnoreCase))
	{
		AHP_PrecisionRifle* Rifle = FindEquippedRifle(Player);
		if (!Rifle)
		{
			Sender->SendChatMessage(
				TEXT("Aucun fusil de precision equipe (glisse-le dans un slot de main)."),
				FLinearColor::Yellow);
			return EExecutionStatus::COMPLETED;
		}

		const FString Report = FString::Printf(
			TEXT("rifle: chargeur %d/%d | reserve %d | equipe %d | etat %d | attache %d"),
			Rifle->GetCurrentAmmo(),
			Rifle->GetMagSize(),
			Rifle->GetSpareAmmunition(UHP_PrecisionRifleAmmo::StaticClass()),
			Rifle->IsEquipped() ? 1 : 0,
			static_cast<int32>(Rifle->GetWeaponState()),
			(Rifle->GetRootComponent() && Rifle->GetRootComponent()->GetAttachParent()) ? 1 : 0);

		Sender->SendChatMessage(Report, FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	FString Report;
	if (!AHP_PrecisionRifle::GiveTo(Player, Report))
	{
		Sender->SendChatMessage(Report, FLinearColor::Red);
		return EExecutionStatus::UNCOMPLETED;
	}

	Sender->SendChatMessage(Report, FLinearColor::Green);
	Sender->SendChatMessage(
		TEXT("S'il est dans l'inventaire, glisse-le dans un slot de main. Puis R pour recharger."),
		FLinearColor::White
	);

	return EExecutionStatus::COMPLETED;
}

EExecutionStatus AHP_PingCommand::HandleRifleScope(UCommandSender* Sender, const TArray<FString>& Arguments,
	AFGCharacterPlayer* Player)
{
	// Le reglage s'applique sur l'arme EQUIPEE : c'est elle qu'on a sous les yeux.
	AHP_PrecisionRifle* Rifle = FindEquippedRifle(Player);
	if (!Rifle)
	{
		Sender->SendChatMessage(
			TEXT("Aucun fusil de precision equipe (glisse-le dans un slot de main)."),
			FLinearColor::Yellow);
		return EExecutionStatus::UNCOMPLETED;
	}

	// /hp rifle scope : les valeurs courantes. C'est la reference pendant le
	// calage : on ajuste, on relit ici, et on figera ces valeurs dans les
	// defauts C++ de AHP_PrecisionRifle une fois le montage bon.
	if (Arguments.Num() == 2)
	{
		const FVector Offset = Rifle->GetScopeMountOffset();
		const FRotator Rotation = Rifle->GetScopeMountRotation();
		Sender->SendChatMessage(FString::Printf(
			TEXT("scope: offset %.1f %.1f %.1f (cm) | rot %.1f %.1f %.1f (deg) | fov %.1f | eye %.1f cm"),
			Offset.X, Offset.Y, Offset.Z,
			Rotation.Pitch, Rotation.Yaw, Rotation.Roll,
			Rifle->GetScopeFOV(), Rifle->GetScopeEyeDistance()), FLinearColor::White);
		Sender->SendChatMessage(FString::Printf(
			TEXT("       tube %d/%d | epaule %.2f s | retour %.2f s"),
			Rifle->GetScopeTubeVariant(), Rifle->GetScopeTubeVariantCount() - 1,
			Rifle->GetScopeBlendInTime(), Rifle->GetScopeBlendOutTime()), FLinearColor::White);
		// Diagnostic : le FOV REELLEMENT rendu. S'il reste a ~90 alors qu'on est en
		// visee (alpha 1.00), le zoom ne s'applique pas — ce n'est alors pas la
		// distance a l'oeil qu'il faut corriger.
		Sender->SendChatMessage(FString::Printf(
			TEXT("       fov rendu %.1f | avancement visee %.2f  (viser + relancer la commande)"),
			Rifle->GetCurrentCameraFOV(), Rifle->GetScopeBlendAlpha()), FLinearColor::White);
		Sender->SendChatMessage(
			TEXT("Reglage : scope offset X Y Z | rot P Y R | fov N | eye N | tube N | in N | out N"),
			FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const FString Setting = Arguments[2].ToLower();

	// /hp rifle scope tube N : change le mesh du corps de lunette a chaud. La
	// geometrie d'un mesh vanilla n'est pas lisible depuis le disque, donc on
	// essaie en jeu au lieu de repayer un ship par candidat.
	if (Setting == TEXT("tube"))
	{
		if (Arguments.Num() < 4)
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Usage : /hp rifle scope tube N (0 a %d). Actuel : %d."),
				Rifle->GetScopeTubeVariantCount() - 1, Rifle->GetScopeTubeVariant()), FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		float Index = 0.0f;
		if (!ParseFloatArg(Arguments[3], Index))
		{
			Sender->SendChatMessage(TEXT("Index invalide : un entier attendu."), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		FString Label;
		if (!Rifle->SetScopeTubeVariant(FMath::RoundToInt(Index), Label))
		{
			Sender->SendChatMessage(FString::Printf(TEXT("scope tube : %s"), *Label), FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		Sender->SendChatMessage(FString::Printf(TEXT("scope %s"), *Label), FLinearColor::Green);
		return EExecutionStatus::COMPLETED;
	}

	// Les deux reglages a trois nombres : offset (cm) et rot (degres).
	if (Setting == TEXT("offset") || Setting == TEXT("rot"))
	{
		if (Arguments.Num() < 6)
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Usage : /hp rifle scope %s A B C (trois nombres)."), *Setting), FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		float A = 0.0f, B = 0.0f, C = 0.0f;
		if (!ParseFloatArg(Arguments[3], A) || !ParseFloatArg(Arguments[4], B) || !ParseFloatArg(Arguments[5], C))
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Valeurs invalides pour %s : trois nombres attendus (ex : 0 -3.5 12)."), *Setting),
				FLinearColor::Red);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		if (Setting == TEXT("offset"))
		{
			Rifle->SetScopeMountOffset(FVector(A, B, C));
			Sender->SendChatMessage(FString::Printf(
				TEXT("scope offset -> %.1f %.1f %.1f (cm)"), A, B, C), FLinearColor::Green);
		}
		else
		{
			Rifle->SetScopeMountRotation(FRotator(A, B, C));
			Sender->SendChatMessage(FString::Printf(
				TEXT("scope rot -> pitch %.1f yaw %.1f roll %.1f (deg)"), A, B, C), FLinearColor::Green);
		}
		return EExecutionStatus::COMPLETED;
	}

	// Les reglages a un nombre : fov (degres), eye (cm), in/out (secondes).
	if (Setting == TEXT("fov") || Setting == TEXT("eye")
		|| Setting == TEXT("in") || Setting == TEXT("out"))
	{
		float Value = 0.0f;
		if (Arguments.Num() < 4 || !ParseFloatArg(Arguments[3], Value))
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Usage : /hp rifle scope %s N (un nombre)."), *Setting), FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
		}

		// in|out : duree de l'epaule et du retour. Reglage de RESSENTI, donc
		// typiquement a tatonner en jeu — d'ou la commande.
		if (Setting == TEXT("in") || Setting == TEXT("out"))
		{
			if (Setting == TEXT("in"))
			{
				Rifle->SetScopeBlendInTime(Value);
			}
			else
			{
				Rifle->SetScopeBlendOutTime(Value);
			}
			Sender->SendChatMessage(FString::Printf(
				TEXT("scope %s -> %.2f s (epaule %.2f s / retour %.2f s, borne 0.02-2)"),
				*Setting, Setting == TEXT("in") ? Rifle->GetScopeBlendInTime() : Rifle->GetScopeBlendOutTime(),
				Rifle->GetScopeBlendInTime(), Rifle->GetScopeBlendOutTime()), FLinearColor::Green);
			return EExecutionStatus::COMPLETED;
		}

		if (Setting == TEXT("fov"))
		{
			Rifle->SetScopeFOV(Value);
			// On relit la valeur : le setter borne (5-120) et applique le zoom
			// immediatement si on est deja en visee. Grossissement ressenti
			// depuis un FOV de base de 90 : tan(45) / tan(fov/2).
			const float AppliedFOV = Rifle->GetScopeFOV();
			const float Magnification =
				FMath::Tan(FMath::DegreesToRadians(45.0f)) /
				FMath::Tan(FMath::DegreesToRadians(AppliedFOV * 0.5f));
			Sender->SendChatMessage(FString::Printf(
				TEXT("scope fov -> %.1f deg (zoom ressenti ~%.1fx depuis 90)"),
				AppliedFOV, Magnification), FLinearColor::Green);
		}
		else
		{
			Rifle->SetScopeEyeDistance(Value);
			Sender->SendChatMessage(FString::Printf(
				TEXT("scope eye -> %.1f cm (borne 12-60 : near clip + parois du tube)"),
				Rifle->GetScopeEyeDistance()), FLinearColor::Green);
		}
		return EExecutionStatus::COMPLETED;
	}

	Sender->SendChatMessage(
		TEXT("Usage : /hp rifle scope [offset X Y Z | rot P Y R | fov N | eye N | tube N | in N | out N]"),
		FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}
