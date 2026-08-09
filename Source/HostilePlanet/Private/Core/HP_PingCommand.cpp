#include "Core/HP_PingCommand.h"

#include "Fauna/HP_FaunaDirector.h"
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
	Usage = FText::FromString(TEXT("/hp [on|off|rifle] - etat du mod ; on|off allume/eteint TOUTE la faune ; rifle donne le fusil de precision (rifle scope : reglage de la lunette)"));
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

		Sender->SendChatMessage(TEXT("Usage : /hp [on|off|rifle]"), FLinearColor::Yellow);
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
		Sender->SendChatMessage(
			TEXT("Reglage : scope offset X Y Z | scope rot P Y R | scope fov N | scope eye N"),
			FLinearColor::White);
		return EExecutionStatus::COMPLETED;
	}

	const FString Setting = Arguments[2].ToLower();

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

	// Les deux reglages a un nombre : fov (degres) et eye (cm).
	if (Setting == TEXT("fov") || Setting == TEXT("eye"))
	{
		float Value = 0.0f;
		if (Arguments.Num() < 4 || !ParseFloatArg(Arguments[3], Value))
		{
			Sender->SendChatMessage(FString::Printf(
				TEXT("Usage : /hp rifle scope %s N (un nombre)."), *Setting), FLinearColor::Yellow);
			return EExecutionStatus::BAD_ARGUMENTS;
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
		TEXT("Usage : /hp rifle scope [offset X Y Z | rot P Y R | fov N | eye N]"),
		FLinearColor::Yellow);
	return EExecutionStatus::BAD_ARGUMENTS;
}
