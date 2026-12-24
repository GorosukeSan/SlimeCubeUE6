"""Level editor tools (MCP): the same operations as the Slime Cube Level Editor panel, on the map prefabs.

Cells: x forward, y right, z up; a block's position is its minimum corner, its size in cells, rot in quarter turns.
"""
import json

import unreal

import toolset_registry
from slime_cube_tools import level_editor as le, level_kinds


def _ok(value) -> str:
    return json.dumps(value, ensure_ascii=False, default=str)


@unreal.uclass()
class LevelEditorTools(unreal.ToolsetDefinition):
    """Slime Cube level editor: maps are prefabs (VersePrefab/Map/PF_Map_<id>), blocks are instances of kind prefabs (LevelKinds/PF_Kind_<kind>)."""

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def list_maps_and_kinds() -> str:
        """Lists the map ids and the block kinds.

        Returns:
            JSON {maps, kinds}.
        """
        return _ok({"maps": le.list_maps(), "kinds": le.list_kinds()})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def open_map(map_id: str, show: bool | None = None) -> str:
        """Makes map_id the map being edited (and opens its prefab editor unless show is false).

        Args:
            map_id: Map id, e.g. m01.
            show: Open the prefab editor. Empty means true.

        Returns:
            JSON summary.
        """
        return _ok(le.open_map(map_id, show=show is not False))

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def get_blocks() -> str:
        """The open map's blocks: name, kind, pos, size, rot.

        Returns:
            JSON list.
        """
        return _ok(le.blocks())

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def place_block(kind: str, x: int, y: int, z: int, size_x: int | None = None, size_y: int | None = None,
                    size_z: int | None = None, rot: int | None = None) -> str:
        """Places a block of a kind in the open map.

        Args:
            kind: Kind name (see list_maps_and_kinds).
            x: Cell X (forward).
            y: Cell Y (right).
            z: Cell Z (up).
            size_x: Size in cells. Empty means 1.
            size_y: Size in cells. Empty means 1.
            size_z: Size in cells. Empty means 1.
            rot: Quarter turns. Empty means 0.

        Returns:
            JSON: the new block's name.
        """
        name = le.place(kind, [x, y, z], [size_x or 1, size_y or 1, size_z or 1], rot or 0)
        return _ok({"name": name})

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def edit_blocks(action: str, names: list[str], dx: int | None = None, dy: int | None = None, dz: int | None = None) -> str:
        """Moves, rotates, duplicates or deletes blocks of the open map.

        Args:
            action: move / rotate / duplicate / delete.
            names: Block names (from get_blocks).
            dx: Cells forward (move, duplicate offset).
            dy: Cells right.
            dz: Cells up.

        Returns:
            JSON result.
        """
        d = [dx or 0, dy or 0, dz or 0]
        if action == "move":
            return _ok({"moved": le.move(names, d)})
        if action == "rotate":
            return _ok({"rotated": le.rotate(names, 1)})
        if action == "duplicate":
            return _ok({"made": le.duplicate(names, d)})
        if action == "delete":
            return _ok({"deleted": le.delete(names)})
        raise ValueError("action must be move / rotate / duplicate / delete")

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def save_map() -> str:
        """Pushes the edits to the map's placed instances, saves the map prefab and renders its thumbnail again.

        Returns:
            JSON {map, saved, thumbnail}.
        """
        return _ok(le.save())

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def render_thumbnails(map_id: str | None = None) -> str:
        """Queues new map thumbnails, rendered by the engine in a play session (the blocks colored by the game, the
        game's lights; the view of the UEFN edition's thumbnails) into T_Map_<id>, the texture the map's card shows.
        Starts Play In Editor if none is running (and stops it when done). Saving a map queues its thumbnail by itself.
        Poll thumbnail_status to see them finish.

        Args:
            map_id: One map (m01 ...). Empty means all maps.

        Returns:
            JSON queue state.
        """
        from slime_cube_tools import thumbnail_queue
        return _ok(thumbnail_queue.enqueue(map_id) if map_id else thumbnail_queue.enqueue_all())

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.READ)
    @staticmethod
    def thumbnail_status() -> str:
        """Where the thumbnail queue is: phase, the map being taken, the maps waiting, and the results so far.

        Returns:
            JSON queue state.
        """
        from slime_cube_tools import thumbnail_queue
        return _ok(thumbnail_queue.status())

    @toolset_registry.tool_call(mode=unreal.ToolAccessMode.WRITE)
    @staticmethod
    def register_kind(block_name: str, kind: str) -> str:
        """Makes a new kind prefab from a block of the open map (same components and values).

        Args:
            block_name: Block to copy.
            kind: New kind name.

        Returns:
            JSON: what was copied.
        """
        return _ok(level_kinds.register_kind(block_name, kind))
