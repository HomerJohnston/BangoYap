#include "BangoActorRegistry.h"
#include "BangoNodeDecorator.h"
#include "BangoYapNodeFields.h"
#include "BangoYapBlockDecorator.h"
#include "BangoYapEditorStyle.h"
#include "BangoYapLineDecorator.h"
#include "Modules/ModuleManager.h"
#include "YapBase/YapCharacterAsset.h"

#define LOCTEXT_NAMESPACE "BangoYapEditor"

namespace BangoYapEditorModulePrivate
{
	/**
	 * TEMPORARY (2026-12-03): false leaves Speech and Prompts undecorated, to see BangoScripts' own slot entry rows (and
	 * its plain node, without BangoYap's header). Set back to true to use BangoYap's rows again.
	 */
	constexpr bool bDecorateEntryBlocks = true;

	bool ShouldDecorateBlock(const FString& Command)
	{
		return bDecorateEntryBlocks || !(Command == TEXT("Speech") || Command == TEXT("Prompts"));
	}
}

/**
 * The BangoYap editor module: draws BangoYap's commands in the Bango graph editor like Yap's Flow dialogue node
 * (node decorators; BangoYap Graph Nodes Plan, in the project).
 */
class FBangoYapEditorModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		FBangoYapEditorStyle::Initialize();

		const TSharedRef<FBangoYapLineDecorator> LineDecorator = MakeShared<FBangoYapLineDecorator>();
		for (const FString& Command : FBangoYapLineDecorator::GetCommandNames())
		{
			Bango::RegisterNodeDecorator(Command, LineDecorator);
		}

		const TSharedRef<FBangoYapBlockDecorator> BlockDecorator = MakeShared<FBangoYapBlockDecorator>();
		for (const FString& Command : FBangoYapBlockDecorator::GetCommandNames())
		{
			if (BangoYapEditorModulePrivate::ShouldDecorateBlock(Command))
			{
				Bango::RegisterNodeDecorator(Command, BlockDecorator);
			}
		}

		// The names offered after @ (completion, the graph's name picker) that have no actor in the level: the
		// project's characters, which can speak with no actor (a narrator). The level's speakers are Bango's own level
		// names (BangoYap's namer, BangoYapEntities.cpp).
		NameListerHandle = UBangoActorRegistry::AddEntityNameLister([](TArray<FBangoEntityNameInfo>& Out)
		{
			for (const BangoYapEditor::FLevelSpeaker& Speaker : BangoYapEditor::GetSpeakerChoices())
			{
				if (!Speaker.ActorLabel.IsEmpty() || BangoYapEditor::FindLevelSpeaker(Speaker.EntityName))
				{
					continue; // in the level: Bango lists it
				}
				FBangoEntityNameInfo& Info = Out.AddDefaulted_GetRef();
				Info.Name = FName(*Speaker.EntityName);
				const UYapCharacterAsset* Character = Speaker.Character.Get();
				const FText Name = Character && !Character->GetCharacterName().IsEmpty() ? Character->GetCharacterName() : FText::FromString(Speaker.ActorLabel);
				Info.Description = FText::Format(LOCTEXT("EntityName_Speaker", "Yap character {0}"), Name.IsEmpty() ? FText::FromString(Speaker.EntityName) : Name);
			}
		});
	}

	virtual void ShutdownModule() override
	{
		// Before this module's code is gone: the graph editor would otherwise keep decorators it can't call.
		if (FModuleManager::Get().IsModuleLoaded(TEXT("BangoScriptsScriptEditor")))
		{
			for (const FString& Command : FBangoYapLineDecorator::GetCommandNames())
			{
				Bango::UnregisterNodeDecorator(Command);
			}
			for (const FString& Command : FBangoYapBlockDecorator::GetCommandNames())
			{
				if (BangoYapEditorModulePrivate::ShouldDecorateBlock(Command))
				{
					Bango::UnregisterNodeDecorator(Command);
				}
			}
		}

		UBangoActorRegistry::RemoveEntityNameLister(NameListerHandle);
		NameListerHandle.Reset();

		FBangoYapEditorStyle::Shutdown();
	}

private:
	FDelegateHandle NameListerHandle;
};

IMPLEMENT_MODULE(FBangoYapEditorModule, BangoYapEditor)

#undef LOCTEXT_NAMESPACE
