#pragma once

// Verse Flow (Window > Tools > Slime Cube Verse Flow): a read-only view of how a component's function runs.
// Pick a class (components only, or all) and one of its functions; the tree shows its branches (if / case), loops,
// concurrency (race / sync / rush / branch / spawn), waits, and calls into the class's own methods (expandable).
// Double-click a line to open the source at that line. The analysis is slime_cube_tools.verse_flow (Python).

#include "CoreMinimal.h"
#include "Dom/JsonObject.h"
#include "HAL/PlatformProcess.h"
#include "Styling/AppStyle.h"
#include "Widgets/Input/SCheckBox.h"
#include "Widgets/Input/SSearchBox.h"
#include "Widgets/Input/SSpinBox.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Layout/SSplitter.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/Views/SListView.h"
#include "Widgets/Views/STreeView.h"

struct FSlimeCubeFlowNode
{
	FString Kind, Text, File;
	int32 Line = 0;
	bool bRecursive = false;
	FString Data;   // reads / writes / where results go, shown at the end of the row
	TArray<TSharedPtr<FSlimeCubeFlowNode>> Children;

	static FString Names(const TSharedPtr<FJsonObject>& O, const TCHAR* Key)
	{
		TArray<FString> Out;
		const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
		if (O->TryGetArrayField(Key, A)) { for (const auto& V : *A) { Out.Add(V->Type == EJson::String ? V->AsString() : FString()); } }
		Out.Remove(FString());
		return FString::Join(Out, TEXT(", "));
	}

	static TSharedPtr<FSlimeCubeFlowNode> FromJson(const TSharedPtr<FJsonObject>& O)
	{
		TSharedPtr<FSlimeCubeFlowNode> N = MakeShared<FSlimeCubeFlowNode>();
		if (!O) { return N; }
		O->TryGetStringField(TEXT("kind"), N->Kind);
		O->TryGetStringField(TEXT("text"), N->Text);
		O->TryGetStringField(TEXT("file"), N->File);
		double L = 0;
		O->TryGetNumberField(TEXT("line"), L);
		N->Line = int32(L);
		O->TryGetBoolField(TEXT("recursive"), N->bRecursive);
		TArray<FString> Parts;
		const FString R = Names(O, TEXT("reads")), W = Names(O, TEXT("writes"));
		if (!R.IsEmpty()) { Parts.Add(TEXT("reads ") + R); }
		if (!W.IsEmpty()) { Parts.Add(TEXT("writes ") + W); }
		const TArray<TSharedPtr<FJsonValue>>* Calls = nullptr;
		if (O->TryGetArrayField(TEXT("calls"), Calls))
		{
			for (const auto& V : *Calls)
			{
				const TSharedPtr<FJsonObject> C = V->AsObject();
				FString Name, Result;
				if (C && C->TryGetStringField(TEXT("name"), Name) && C->TryGetStringField(TEXT("result"), Result) && !Result.IsEmpty())
				{
					Parts.Add(FString::Printf(TEXT("%s() -> %s"), *Name, *Result));
				}
			}
		}
		FString Result;
		if (O->TryGetStringField(TEXT("result"), Result) && !Result.IsEmpty()) { Parts.Add(TEXT("-> ") + Result); }
		FString Ret, Effects;
		if (O->TryGetStringField(TEXT("returns"), Ret) && !Ret.IsEmpty()) { Parts.Add(TEXT("returns ") + Ret); }
		if (O->TryGetStringField(TEXT("effects"), Effects) && !Effects.IsEmpty()) { Parts.Add(Effects); }
		N->Data = FString::Join(Parts, TEXT("   "));
		const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
		if (O->TryGetArrayField(TEXT("children"), C))
		{
			for (const auto& V : *C) { N->Children.Add(FromJson(V->AsObject())); }
		}
		return N;
	}

	/** Short tag and colour per kind, so branches, concurrency and waits stand out. */
	static TPair<FString, FLinearColor> Badge(const FString& Kind)
	{
		static const TMap<FString, TPair<FString, FLinearColor>> Map = {
			{TEXT("function"), {TEXT("FUNC"), FLinearColor(0.35f, 0.35f, 0.4f)}},
			{TEXT("if"), {TEXT("IF"), FLinearColor(0.85f, 0.55f, 0.1f)}},
			{TEXT("elseif"), {TEXT("ELSE IF"), FLinearColor(0.85f, 0.55f, 0.1f)}},
			{TEXT("else"), {TEXT("ELSE"), FLinearColor(0.7f, 0.45f, 0.1f)}},
			{TEXT("case"), {TEXT("CASE"), FLinearColor(0.8f, 0.4f, 0.1f)}},
			{TEXT("arm"), {TEXT("=>"), FLinearColor(0.65f, 0.35f, 0.1f)}},
			{TEXT("for"), {TEXT("FOR"), FLinearColor(0.2f, 0.55f, 0.85f)}},
			{TEXT("loop"), {TEXT("LOOP"), FLinearColor(0.2f, 0.45f, 0.85f)}},
			{TEXT("race"), {TEXT("RACE"), FLinearColor(0.75f, 0.2f, 0.6f)}},
			{TEXT("sync"), {TEXT("SYNC"), FLinearColor(0.6f, 0.25f, 0.8f)}},
			{TEXT("rush"), {TEXT("RUSH"), FLinearColor(0.7f, 0.25f, 0.7f)}},
			{TEXT("branch"), {TEXT("BRANCH"), FLinearColor(0.55f, 0.3f, 0.85f)}},
			{TEXT("spawn"), {TEXT("SPAWN"), FLinearColor(0.5f, 0.3f, 0.9f)}},
			{TEXT("defer"), {TEXT("DEFER"), FLinearColor(0.45f, 0.45f, 0.55f)}},
			{TEXT("await"), {TEXT("WAIT"), FLinearColor(0.2f, 0.7f, 0.5f)}},
			{TEXT("call"), {TEXT("CALL"), FLinearColor(0.25f, 0.6f, 0.3f)}},
			{TEXT("return"), {TEXT("RETURN"), FLinearColor(0.75f, 0.25f, 0.25f)}},
			{TEXT("break"), {TEXT("BREAK"), FLinearColor(0.75f, 0.25f, 0.25f)}},
		};
		if (const TPair<FString, FLinearColor>* P = Map.Find(Kind)) { return *P; }
		return {FString(), FLinearColor::Transparent};
	}
};

class SSlimeCubeVerseFlow : public SCompoundWidget
{
public:
	DECLARE_DELEGATE_RetVal_TwoParams(TSharedPtr<FJsonObject>, FCall, const FString&, const TSharedRef<FJsonObject>&);

	SLATE_BEGIN_ARGS(SSlimeCubeVerseFlow) {}
		SLATE_EVENT(FCall, Call)
	SLATE_END_ARGS()

	void Construct(const FArguments& InArgs)
	{
		Call = InArgs._Call;
		ChildSlot
		[
			SNew(SSplitter)
			+ SSplitter::Slot().Value(0.3f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(6)
				[
					SNew(SSearchBox).HintText(NSLOCTEXT("SlimeCube", "FindClass", "Find a class"))
					.OnTextChanged_Lambda([this](const FText& T) { Filter = T.ToString(); LoadClasses(); })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(6, 0)
				[
					SNew(SCheckBox)
					.IsChecked_Lambda([this] { return bComponentsOnly ? ECheckBoxState::Checked : ECheckBoxState::Unchecked; })
					.OnCheckStateChanged_Lambda([this](ECheckBoxState S) { bComponentsOnly = S == ECheckBoxState::Checked; LoadClasses(); })
					[SNew(STextBlock).Text(NSLOCTEXT("SlimeCube", "CompOnly", "Components only"))]
				]
				+ SVerticalBox::Slot().FillHeight(0.6f).Padding(6)
				[
					SAssignNew(ClassList, SListView<TSharedPtr<FString>>)
					.ListItemsSource(&Classes)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow_Lambda([](TSharedPtr<FString> S, const TSharedRef<STableViewBase>& Owner)
					{
						return SNew(STableRow<TSharedPtr<FString>>, Owner)[SNew(STextBlock).Text(FText::FromString(*S))];
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<FString> S, ESelectInfo::Type) { if (S) { ClassName = *S; LoadFunctions(); } })
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(6, 4)[SNew(STextBlock).Text(NSLOCTEXT("SlimeCube", "Funcs", "Functions"))]
				+ SVerticalBox::Slot().FillHeight(0.4f).Padding(6)
				[
					SAssignNew(FunctionList, SListView<TSharedPtr<FString>>)
					.ListItemsSource(&Functions)
					.SelectionMode(ESelectionMode::Single)
					.OnGenerateRow_Lambda([](TSharedPtr<FString> S, const TSharedRef<STableViewBase>& Owner)
					{
						return SNew(STableRow<TSharedPtr<FString>>, Owner)[SNew(STextBlock).Text(FText::FromString(*S))];
					})
					.OnSelectionChanged_Lambda([this](TSharedPtr<FString> S, ESelectInfo::Type) { if (S) { FunctionName = *S; LoadFlow(); } })
				]
			]
			+ SSplitter::Slot().Value(0.7f)
			[
				SNew(SVerticalBox)
				+ SVerticalBox::Slot().AutoHeight().Padding(6)
				[
					SNew(SHorizontalBox)
					+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
					[
						SNew(STextBlock).Text_Lambda([this]
						{
							return ClassName.IsEmpty() ? NSLOCTEXT("SlimeCube", "PickStart", "Pick a class and a function to start from (read only)")
								: FText::FromString(FunctionName.IsEmpty() ? ClassName : ClassName + TEXT(" . ") + FunctionName);
						})
					]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
					[SNew(STextBlock).Text(NSLOCTEXT("SlimeCube", "Depth", "Call depth"))]
					+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center)
					[
						SNew(SBox).WidthOverride(60)
						[
							SNew(SSpinBox<int32>).MinValue(0).MaxValue(6).Delta(1)
							.ToolTipText(NSLOCTEXT("SlimeCube", "DepthTip", "How many levels of calls into the class's own methods are expanded"))
							.Value_Lambda([this] { return Depth; })
							.OnValueCommitted_Lambda([this](int32 V, ETextCommit::Type) { Depth = V; LoadFlow(); })
						]
					]
				]
				+ SVerticalBox::Slot().FillHeight(1).Padding(6, 0, 6, 6)
				[
					SNew(SSplitter).Orientation(Orient_Vertical)
					+ SSplitter::Slot().Value(0.7f)
					[
					SAssignNew(Tree, STreeView<TSharedPtr<FSlimeCubeFlowNode>>)
					.TreeItemsSource(&Roots)
					.SelectionMode(ESelectionMode::Single)
					.OnGetChildren_Lambda([](TSharedPtr<FSlimeCubeFlowNode> N, TArray<TSharedPtr<FSlimeCubeFlowNode>>& Out) { Out = N->Children; })
					.OnGenerateRow_Lambda([this](TSharedPtr<FSlimeCubeFlowNode> N, const TSharedRef<STableViewBase>& Owner) { return MakeRow(N, Owner); })
					.OnMouseButtonDoubleClick_Lambda([](TSharedPtr<FSlimeCubeFlowNode> N) { OpenSource(N); })
					]
					+ SSplitter::Slot().Value(0.3f)
					[
						SNew(SVerticalBox)
						+ SVerticalBox::Slot().AutoHeight().Padding(0, 4)
						[SNew(STextBlock).Text(NSLOCTEXT("SlimeCube", "Deps", "Dependencies (double-click a caller or a method to follow it)"))]
						+ SVerticalBox::Slot().FillHeight(1)
						[
							SAssignNew(DepList, SListView<TSharedPtr<FDep>>)
							.ListItemsSource(&Deps)
							.SelectionMode(ESelectionMode::Single)
							.OnGenerateRow_Lambda([](TSharedPtr<FDep> D, const TSharedRef<STableViewBase>& Owner)
							{
								return SNew(STableRow<TSharedPtr<FDep>>, Owner)
								[
									SNew(SHorizontalBox)
									+ SHorizontalBox::Slot().AutoWidth().Padding(0, 0, 8, 0)
									[SNew(SBox).MinDesiredWidth(110)[SNew(STextBlock).Text(FText::FromString(D->Group)).ColorAndOpacity(FSlateColor::UseSubduedForeground())]]
									+ SHorizontalBox::Slot().FillWidth(1)[SNew(STextBlock).Text(FText::FromString(D->Text))]
								];
							})
							.OnMouseButtonDoubleClick_Lambda([this](TSharedPtr<FDep> D) { if (D && !D->Function.IsEmpty()) { Follow(D->Class, D->Function); } })
						]
					]
				]
				+ SVerticalBox::Slot().AutoHeight().Padding(6)
				[
					SNew(STextBlock).ColorAndOpacity(FSlateColor::UseSubduedForeground())
					.Text_Lambda([this] { return FText::FromString(Status); })
				]
			]
		];
		LoadClasses();
	}

private:
	struct FDep { FString Group, Text, Class, Function; };
	TArray<TSharedPtr<FDep>> Deps;
	TSharedPtr<SListView<TSharedPtr<FDep>>> DepList;

	void Follow(const FString& InClass, const FString& InFunction)
	{
		ClassName = InClass.IsEmpty() ? ClassName : InClass;
		LoadFunctions();
		FunctionName = InFunction;
		LoadFlow();
	}

	void ReadDeps(const TSharedPtr<FJsonObject>& D)
	{
		Deps.Reset();
		if (D)
		{
			auto AddNames = [&](const TCHAR* Key, const FString& Group)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (!D->TryGetArrayField(Key, A)) { return; }
				for (const auto& V : *A) { Deps.Add(MakeShared<FDep>(FDep{Group, V->AsString()})); }
			};
			auto AddRefs = [&](const TCHAR* Key, const FString& Group, const TCHAR* NameKey)
			{
				const TArray<TSharedPtr<FJsonValue>>* A = nullptr;
				if (!D->TryGetArrayField(Key, A)) { return; }
				for (const auto& V : *A)
				{
					const TSharedPtr<FJsonObject> O = V->AsObject();
					if (!O) { continue; }
					FString Cls, Fn;
					O->TryGetStringField(TEXT("class"), Cls);
					O->TryGetStringField(NameKey, Fn);
					double Line = 0;
					O->TryGetNumberField(TEXT("line"), Line);
					Deps.Add(MakeShared<FDep>(FDep{Group, FString::Printf(TEXT("%s%s%s   (line %d)"), *Cls, Cls.IsEmpty() ? TEXT("") : TEXT("."), *Fn, int32(Line)), Cls, Fn}));
				}
			};
			AddRefs(TEXT("called_by"), TEXT("called by"), TEXT("function"));
			AddRefs(TEXT("methods_called"), TEXT("calls"), TEXT("name"));
			AddNames(TEXT("fields_read"), TEXT("reads field"));
			AddNames(TEXT("fields_written"), TEXT("writes field"));
			AddNames(TEXT("events"), TEXT("event"));
		}
		if (DepList) { DepList->RequestListRefresh(); }
	}

	FCall Call;
	TArray<TSharedPtr<FString>> Classes, Functions;
	TArray<TSharedPtr<FSlimeCubeFlowNode>> Roots;
	TSharedPtr<SListView<TSharedPtr<FString>>> ClassList, FunctionList;
	TSharedPtr<STreeView<TSharedPtr<FSlimeCubeFlowNode>>> Tree;
	FString Filter, ClassName, FunctionName, Status;
	bool bComponentsOnly = true;
	int32 Depth = 2;

	TSharedPtr<FJsonObject> Run(const FString& Op, const TSharedRef<FJsonObject>& Args)
	{
		TSharedPtr<FJsonObject> R = Call.IsBound() ? Call.Execute(Op, Args) : MakeShared<FJsonObject>();
		FString Error;
		Status = R && R->TryGetStringField(TEXT("error"), Error) ? TEXT("Error: ") + Error : FString();
		return R;
	}

	void LoadClasses()
	{
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("filter"), Filter);
		A->SetBoolField(TEXT("components_only"), bComponentsOnly);
		TSharedPtr<FJsonObject> R = Run(TEXT("classes"), A);
		Classes.Reset();
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (R && R->TryGetArrayField(TEXT("classes"), L))
		{
			for (const auto& V : *L) { Classes.Add(MakeShared<FString>(V->AsObject()->GetStringField(TEXT("name")))); }
		}
		ClassList->RequestListRefresh();
	}

	void LoadFunctions()
	{
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("class"), ClassName);
		TSharedPtr<FJsonObject> R = Run(TEXT("functions"), A);
		Functions.Reset();
		FunctionName.Reset();
		const TArray<TSharedPtr<FJsonValue>>* L = nullptr;
		if (R && R->TryGetArrayField(TEXT("functions"), L))
		{
			for (const auto& V : *L) { Functions.Add(MakeShared<FString>(V->AsObject()->GetStringField(TEXT("name")))); }
		}
		FunctionList->RequestListRefresh();
		Roots.Reset();
		Tree->RequestTreeRefresh();
	}

	void LoadFlow()
	{
		if (ClassName.IsEmpty() || FunctionName.IsEmpty()) { return; }
		TSharedRef<FJsonObject> A = MakeShared<FJsonObject>();
		A->SetStringField(TEXT("class"), ClassName);
		A->SetStringField(TEXT("function"), FunctionName);
		A->SetNumberField(TEXT("depth"), Depth);
		TSharedPtr<FJsonObject> R = Run(TEXT("flow"), A);
		Roots.Reset();
		const TSharedPtr<FJsonObject>* F = nullptr;
		if (R && R->TryGetObjectField(TEXT("flow"), F)) { Roots.Add(FSlimeCubeFlowNode::FromJson(*F)); }
		const TSharedPtr<FJsonObject>* D = nullptr;
		ReadDeps(R && R->TryGetObjectField(TEXT("deps"), D) ? *D : nullptr);
		Tree->RequestTreeRefresh();
		for (const auto& N : Roots) { ExpandAll(N); }
	}

	void ExpandAll(const TSharedPtr<FSlimeCubeFlowNode>& N)
	{
		Tree->SetItemExpansion(N, true);
		for (const auto& C : N->Children) { if (C->Kind != TEXT("call")) { ExpandAll(C); } }   // calls start folded
	}

	TSharedRef<ITableRow> MakeRow(TSharedPtr<FSlimeCubeFlowNode> N, const TSharedRef<STableViewBase>& Owner)
	{
		const TPair<FString, FLinearColor> B = FSlimeCubeFlowNode::Badge(N->Kind);
		return SNew(STableRow<TSharedPtr<FSlimeCubeFlowNode>>, Owner)
			.ToolTipText(FText::FromString(FString::Printf(TEXT("%s:%d%s"), *FPaths::GetCleanFilename(N->File), N->Line, N->bRecursive ? TEXT("  (calls itself)") : TEXT(""))))
			[
				SNew(SHorizontalBox)
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(0, 1, 6, 1)
				[
					SNew(SBox).MinDesiredWidth(56).Visibility(B.Key.IsEmpty() ? EVisibility::Collapsed : EVisibility::Visible)
					[
						SNew(SBorder).BorderImage(FAppStyle::GetBrush("WhiteBrush")).BorderBackgroundColor(B.Value).Padding(FMargin(5, 1)).HAlign(HAlign_Center)
						[SNew(STextBlock).Text(FText::FromString(B.Key)).Font(FAppStyle::GetFontStyle("SmallFontBold")).ColorAndOpacity(FLinearColor::White)]
					]
				]
				+ SHorizontalBox::Slot().FillWidth(1).VAlign(VAlign_Center)
				[
					SNew(STextBlock).Text(FText::FromString(N->Text)).Font(FAppStyle::GetFontStyle("MonoFont"))
					.ColorAndOpacity(N->Kind == TEXT("stmt") ? FSlateColor::UseSubduedForeground() : FSlateColor::UseForeground())
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(12, 0, 0, 0)
				[
					SNew(STextBlock).Text(FText::FromString(N->Data)).ColorAndOpacity(FLinearColor(0.45f, 0.75f, 0.95f))
					.Font(FAppStyle::GetFontStyle("SmallFont"))
				]
				+ SHorizontalBox::Slot().AutoWidth().VAlign(VAlign_Center).Padding(8, 0)
				[
					SNew(STextBlock).Text(FText::AsNumber(N->Line)).ColorAndOpacity(FSlateColor::UseSubduedForeground())
				]
			];
	}

	static void OpenSource(const TSharedPtr<FSlimeCubeFlowNode>& N)
	{
		if (!N || N->File.IsEmpty()) { return; }
		// VS Code when it is on the PATH (it goes to the line); otherwise whatever opens .verse files
		const FString Args = FString::Printf(TEXT("/c code -g \"%s:%d\""), *N->File, FMath::Max(1, N->Line));
		FProcHandle H = FPlatformProcess::CreateProc(TEXT("cmd.exe"), *Args, true, true, true, nullptr, 0, nullptr, nullptr);
		if (!H.IsValid()) { FPlatformProcess::LaunchFileInDefaultExternalApplication(*N->File); }
	}
};
