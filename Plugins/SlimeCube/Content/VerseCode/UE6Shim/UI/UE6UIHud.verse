using { /Verse.org/Simulation }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim }

# The Fortnite HUD part of /Fortnite.com/UI. UE6 has no Fortnite HUD, so every call is accepted and does nothing.

# Used to identify a HUD element.
hud_element_identifier<public> := class<abstract>{}

creative_hud_identifier_all<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_build_menu<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_crafting_resources<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_elimination_counter<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_equipped_item<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_experience_level<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_experience_supercharged<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_experience_ui<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_health<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_health_numbers<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_hud_info<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_interaction_prompts<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_map_prompts<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_mimimap<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_minimap<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_pickup_stream<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_player_count<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_player_inventory<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_round_info<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_round_timer<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_shield_numbers<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_shileds<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_shields<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_storm_notifications<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_storm_timer<public> := class<final>(hud_element_identifier){}
creative_hud_identifier_team_info<public> := class<final>(hud_element_identifier){}
player_hud_identifier_all<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_wood<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_stone<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_metal<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_permanite<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_gold_currency<public> := class<final>(hud_element_identifier){}
hud_identifier_world_resource_ingredient<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_weapons<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_loot<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_movement<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_vehicle<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_healing<public> := class<final>(hud_element_identifier){}
hud_identifier_visual_sound_effect_all<public> := class<final>(hud_element_identifier){}

# Shows / hides HUD elements (no-op in UE6).
fort_hud_controller<public> := class<final>:
    ShowElements<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
    HideElements<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
    ResetElementVisibility<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
    ShowElementsForPlayer<public>(Player:player, HUDElements:[]hud_element_identifier)<transacts>:void = {}
    HideElementsForPlayer<public>(Player:player, HUDElements:[]hud_element_identifier)<transacts>:void = {}
    ResetElementsForPlayer<public>(Player:player, HUDElements:[]hud_element_identifier)<transacts>:void = {}

# The HUD controller of the playspace (no-op in UE6).
(Playspace:fort_playspace).GetHUDController<public>()<transacts>:fort_hud_controller = fort_hud_controller{}

# Deprecated in UEFN; no-op.
(PlayerUI:player_ui).ShowHUDElements<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
(PlayerUI:player_ui).HideHUDElements<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
(PlayerUI:player_ui).ResetHUDElementVisibility<public>(HUDElements:[]hud_element_identifier)<transacts>:void = {}
