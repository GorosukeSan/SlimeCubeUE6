using { /Verse.org/SpatialMath }
using { /Verse.org/Assets }
using { /SlimeCubeUE6.com/SlimeCube/UE6Input }

# UE6 stand-in for UEFN's /Fortnite.com/Input (kept apart from the /Verse.org/Input stand-in so that only files that
# used /Fortnite.com/Input see the name Character, as in UEFN).
# ---- the Fortnite input actions, mapped to this project's Enhanced Input assets (Plugins/SlimeCube/Content/UE6Input) ----
Character<public> := module:
    Jump<public>:input_action(logic) = IA_Jump
    Crouch<public>:input_action(logic) = IA_Crouch
    WeaponPrimary<public>:input_action(logic) = IA_WeaponPrimary
    WeaponSecondary<public>:input_action(logic) = IA_WeaponSecondary
    Move<public>:input_action(vector3) = IA_Move
    # One mapping context holds every action, so both Fortnite mappings are the same here
    TraversalMapping<public>:input_mapping = IMC_Game
    RangedWeaponMapping<public>:input_mapping = IMC_Game

