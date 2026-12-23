# Runs when the editor starts (the project's Content/Python is on the Python path).
# Registers the Slime Cube editor tools so they show up in the editor's MCP server and in Python.
from slime_cube_tools import toolsets

toolsets._registration.register()