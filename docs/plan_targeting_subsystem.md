# Plan — UHP_TargetingSubsystem (#54)

**Le plan vit dans l'issue, pas ici** :
<https://github.com/lepetitglacon/HostilePlanet/issues/54#issuecomment-5258117890>

Ce fichier n'est qu'un panneau indicateur : dupliquer le plan en local le ferait diverger de la
carte au premier arbitrage. Ce qui suit est le strict minimum pour savoir de quoi on parle avant
d'ouvrir le lien.

## Le problème en une phrase

Chaque tourelle parcourt tous les acteurs créature du monde à chaque scan et tire une trace de
ligne de vue synchrone par candidat : 20 tourelles = 20 parcours, et 80 % du coût est dans les
traces (banc #81 : 21,6 ms/s de scan dont 17,4 de LOS, à 25 tourelles × 500 mobs).

## Les décisions structurantes

1. **Une cible unifiée** — `FHP_TargetHandle` porte soit un acteur, soit un `FHP_MobRecord` du
   director. Une tourelle hors champ tire donc pour de vrai sur des mobs qui n'ont pas d'acteur.
2. **Logique ≠ présentation** — le pivot de la tête et les VFX ne tournent que si le joueur est à
   portée visuelle ; le test est fait une fois par tick par le subsystem, pas par chaque tourelle.
3. **Hachage spatial uniforme, pas de quadtree** — densité à peu près uniforme, rayon de requête
   borné par la portée d'arme, effectif plafonné par le budget du director : le rééquilibrage d'un
   quadtree coûterait plus que ce qu'il fait gagner. Deux mailles distinctes : ~50 m pour l'index
   de ciblage, 100 m (`FHP_ThreatGrid`) pour le registre de défense qui servira #57.
4. **LOS asynchrone**, plafond de traces par frame, cache court par cible.
5. **La stratégie de ciblage est une donnée** (`FHP_TargetingPolicy` sur le descriptor de la
   tourelle) : priorité par espèce, anti-doublon, target-until-death.

## Où sont les choses

| Quoi | Où |
|---|---|
| Le scan à remplacer | `Source/HostilePlanet/Private/Turrets/HP_TurretComponent.cpp` (`AcquireTarget`, `HasLineOfSight`) |
| Les records de mobs | `Source/HostilePlanet/Public/Fauna/HP_CreatureGroup.h` (`FHP_MobRecord`, `FHP_CreatureGroup`) |
| Le director | `Source/HostilePlanet/*/Fauna/HP_FaunaDirector.*` |
| La grille de menace | `Source/HostilePlanet/Public/Threat/HP_ThreatGrid.h` (maille 100 m, constante) |
| Le banc et ses mesures | `Source/HostilePlanet/*/Turrets/HP_TurretBench.*`, CSV dans `docs/bench/` |
| La config | `Source/HostilePlanet/*/Core/HP_ModConfiguration.*` |
