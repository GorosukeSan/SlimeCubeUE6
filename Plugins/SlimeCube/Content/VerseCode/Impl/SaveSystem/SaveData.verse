using { /Verse.org/Simulation }
using { /SlimeCubeUE6.com/SlimeCubeGlue }

# UE6 edition of the UEFN save data. Same functions, same meaning; the storage differs:
#   UEFN keeps a persistable save_data in a module-scope weak_map(player, ...) (the island's save). UE6's Verse allows no
#   persistent var in this package, so the data lives in a USaveGame on the C++ side (one slot per local player,
#   Saved/SaveGames/SlimeCube_<n>.sav), reached through the glue's Save* natives. Every change is written at once.
# Rules kept from UEFN: every function checks Player.IsActive[] first; the Library never holds save data.

# The save data of one player (a snapshot made from the save; changing it does not save anything)
save_data<public> := class<final>:
    # Layout version, for later migrations. 1 = first release
    Version<public>:int = 1
    # Ids unlocked in collections
    CollectionIds<public>:[]string = array{}
    # Best clear time per map, in seconds, keyed by MapId
    BestSeconds<public>:[string]float = map{}
    # Missions achieved, as "<MapId>/<mission id>"
    MissionIds<public>:[]string = array{}

SaveCollectionList<internal>:string = "collection"
SaveMissionList<internal>:string = "missions"

# The player's save data (empty if nothing is saved yet). Fails if the player is not active
(Player:player).GetSaveData<public>()<decides><transacts>:save_data =
    Player.IsActive[]
    var Times:[string]float = map{}
    for (MapId : SaveBestMapIds(Player), Seconds := SaveBestGet[Player, MapId]):
        if (set Times[MapId] = Seconds) {}
    save_data{CollectionIds := SaveListGet(Player, SaveCollectionList), MissionIds := SaveListGet(Player, SaveMissionList), BestSeconds := Times}

# Succeeds if Id is among the player's unlocked collection ids. Fails if the player is not active
(Player:player).HasCollectionId<public>(Id:string)<decides><transacts>:void =
    Player.IsActive[]
    SaveListGet(Player, SaveCollectionList).Find[Id]

# Adds Id to the player's unlocked collection ids. true if it was added now (false if already there, or the player is not active)
(Player:player).AddCollectionId<public>(Id:string)<transacts>:logic =
    if (Player.IsActive[]):
        # (the native writes; it is called outside any failable expression, as C++ effects do not roll back)
        Added := SaveListAdd(Player, SaveCollectionList, Id)
        if (Added = 1) then true else false
    else:
        false

# Succeeds if the mission saved under Id ("<MapId>/<mission id>") is achieved. Fails if the player is not active
(Player:player).HasMissionId<public>(Id:string)<decides><transacts>:void =
    Player.IsActive[]
    SaveListGet(Player, SaveMissionList).Find[Id]

# Remembers the mission saved under Id as achieved. true if it is new (false if already there, or the player is not active)
(Player:player).AddMissionId<public>(Id:string)<transacts>:logic =
    if (Player.IsActive[]):
        Added := SaveListAdd(Player, SaveMissionList, Id)
        if (Added = 1) then true else false
    else:
        false

# The player's saved best time on MapId (seconds). Fails if there is none or the player is not active
(Player:player).GetSavedBestSeconds<public>(MapId:string)<decides><transacts>:float =
    Player.IsActive[]
    SaveBestGet[Player, MapId]

# Saves Seconds as the player's best on MapId if it is better than what is saved. true if it was saved
(Player:player).SaveBestSeconds<public>(MapId:string, Seconds:float)<transacts>:logic =
    if (Player.IsActive[]):
        Saved := SaveBestSet(Player, MapId, Seconds)
        if (Saved = 1) then true else false
    else:
        false
