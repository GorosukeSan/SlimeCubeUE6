#pragma once

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"

namespace SlimeCubePanel
{
	/** Runs one action of a panel (slime_cube_tools.<Module>) in the editor's Python and returns its JSON result (with an "error" field when it failed). */
	TSharedPtr<FJsonObject> CallPython(const FString& Op, const TSharedRef<FJsonObject>& Args, const TCHAR* Module = TEXT("level_editor_panel"));
}
