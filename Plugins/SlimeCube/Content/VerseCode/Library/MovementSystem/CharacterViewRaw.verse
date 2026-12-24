using { /Verse.org/SpatialMath }
using { /SlimeCubeUE6.com/SlimeCube/VerseCode/UE6Shim }
using { /Verse.org/Assets }

# UE6 edition: the character stand-in already answers in Verse coordinates, so these only name them the Unreal way (X forward, Y right, Z up)
(FortCharacter:fort_character).GetViewLocationXYZ<internal>()<transacts>:tuple(float, float, float) =
    Location := FortCharacter.GetViewLocation()
    (Location.Forward, -Location.Left, Location.Up)

(FortCharacter:fort_character).GetViewForwardXYZ<internal>()<transacts>:tuple(float, float, float) =
    Forward := FortCharacter.GetViewRotation().GetForwardAxis()
    (Forward.Forward, -Forward.Left, Forward.Up)
