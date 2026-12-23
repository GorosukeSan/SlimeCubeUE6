#include "Modules/ModuleManager.h"
#include "Modules/ModuleInterface.h"
#include "IVersePrintHandler.h"
#include "IVersePrintModule.h"
#include "Templates/NonNullPointer.h"
#include "VerseString.h"
#include "Session/VerseSession.h"

// Verse `Print` has no output of its own in this engine: a handler has to take it. Lines go to this log category.
DEFINE_LOG_CATEGORY_STATIC(LogSlimeCubeVerse, Log, All);

class FSlimeCubePrintHandler : public IVersePrintHandler
{
public:
	virtual void Print(verse::string const& Message, TOptional<double> const& Duration,
		TOptional<verse::color> const& Color) override
	{
		const FString Text = VerseStringToFString(Message);
		if (Text.StartsWith(TEXT("WARN|")))
		{
			UE_LOGF(LogSlimeCubeVerse, Warning, "%ls", *Text);
		}
		else
		{
			UE_LOGF(LogSlimeCubeVerse, Display, "%ls", *Text);
		}
	}

	virtual void Print(TNonNullPtr<verse::message> Message, TOptional<double> const& Duration,
		TOptional<verse::color> const& Color, const UObject* WorldContext) override
	{
	}
};

static FSlimeCubePrintHandler GSlimeCubePrintHandler;

class FSlimeCubeGlueModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		IVersePrintModule::Get().RegisterPrintHandler(&GSlimeCubePrintHandler);
		// UEFN tells Verse whether the island runs in edit, a private build or live (session.Environment); UE6 sets
		// nothing, so the game would read "not set" (an error, then Live). The editor and its Play In Editor count as
		// Edit, a packaged game as Live (session_environment_gate keeps its edit-only maps, such as Debug, in the editor)
		verse::session::SetEnvironment(GIsEditor ? ::Esession_environment::Edit : ::Esession_environment::Live);
	}

	virtual void ShutdownModule() override
	{
		if (auto* M = FModuleManager::GetModulePtr<IVersePrintModule>("VersePrint"))
		{
			M->UnregisterPrintHandler(&GSlimeCubePrintHandler);
		}
	}
};

IMPLEMENT_MODULE(FSlimeCubeGlueModule, SlimeCubeGlue)