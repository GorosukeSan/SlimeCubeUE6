from slime_cube_tools.toolsets.slime_cube import SlimeCubeTools
from slime_cube_tools.toolsets.camera import CameraTools
from slime_cube_tools.toolsets.level_editor_tools import LevelEditorTools
from slime_cube_tools.toolsets.input_tools import InputTools
from toolset_registry.registration import Registration

_registration = Registration([SlimeCubeTools, CameraTools, LevelEditorTools, InputTools])
