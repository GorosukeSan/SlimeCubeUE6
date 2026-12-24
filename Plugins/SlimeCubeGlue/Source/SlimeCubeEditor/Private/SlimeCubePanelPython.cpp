#include "SlimeCubePanelPython.h"

#include "IPythonScriptPlugin.h"
#include "Policies/CondensedJsonPrintPolicy.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "SlimeCubeEditorLibrary.h"

namespace
{
	FString PyString(const FString& S)
	{
		FString E = S.Replace(TEXT("\\"), TEXT("\\\\")).Replace(TEXT("'"), TEXT("\\'")).Replace(TEXT("\r"), TEXT("\\r")).Replace(TEXT("\n"), TEXT("\\n"));
		return TEXT("'") + E + TEXT("'");
	}
}

TSharedPtr<FJsonObject> SlimeCubePanel::CallPython(const FString& Op, const TSharedRef<FJsonObject>& Args, const TCHAR* Module)
{
	FString ArgsJson;
	// one line: the JSON goes into a Python string literal
	const TSharedRef<TJsonWriter<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>> Writer = TJsonWriterFactory<TCHAR, TCondensedJsonPrintPolicy<TCHAR>>::Create(&ArgsJson);
	FJsonSerializer::Serialize(Args, Writer);
	IPythonScriptPlugin* Py = IPythonScriptPlugin::Get();
	TSharedPtr<FJsonObject> Out = MakeShared<FJsonObject>();
	if (!Py || !Py->IsPythonAvailable())
	{
		Out->SetStringField(TEXT("error"), TEXT("Python is not available"));
		return Out;
	}
	FPythonCommandEx Cmd;
	Cmd.ExecutionMode = EPythonCommandExecutionMode::ExecuteFile;
	Cmd.Command = FString::Printf(TEXT("import slime_cube_tools.%s as _sc_panel\n_sc_panel.call(%s, %s)\n"),
	                              Module, *PyString(Op), *PyString(ArgsJson));
	Py->ExecPythonCommandEx(Cmd);
	const FString Result = USlimeCubeEditorLibrary::TakePanelResult();
	TSharedPtr<FJsonObject> Parsed;
	if (!Result.IsEmpty() && FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Result), Parsed) && Parsed.IsValid())
	{
		return Parsed;
	}
	Out->SetStringField(TEXT("error"), Result.IsEmpty() ? FString(TEXT("no result (see the Output Log)")) : Result);
	return Out;
}
