#include "CustomArt.h"
#include "Extras.h"
#include "Hotkey.h"
#include "HudLayer.h"
#include "Needs.h"
#include "PinnedItems.h"
#include "Settings.h"
#include "SettingsUI.h"
#include "Styles.h"

namespace
{
	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kPostLoad:
			// Every plugin is loaded now, SKSE Menu Framework included. Extra icons
			// first: the settings are saved under their names.
			Extras::Scan();
			// 3.1: players' own pictures (Interface/NeedsWidget/custom/) into the icons folder.
			CustomArt::Convert("Data/Interface/NeedsWidget/custom", "Data/Interface/NeedsWidget/icons", [](const std::string& a_line) { logs::info("{}", a_line); });
			Styles::Scan();  // before Settings::Load: its log line and colours look the style up
			Settings::Load();
			SettingsUI::Register();
			break;
		case SKSE::MessagingInterface::kDataLoaded:
			Needs::Init();
			PinnedItems::Init();
			SettingsUI::RegisterNeeds();
			HudLayer::Register();
			Hotkey::Init();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			HudLayer::SetGameLoading(true);
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
		case SKSE::MessagingInterface::kNewGame:
			HudLayer::SetGameLoading(false);
			PinnedItems::MarkChanged();
			HudLayer::Show();
			break;
		default:
			break;
		}
	}
}

SKSEPluginLoad(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);
	logs::info("NeedsWidget {} loaded", SKSE::PluginDeclaration::GetSingleton()->GetVersion().string());
	SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	return true;
}
