#pragma once

#include <cstdint>

// 3.2 Pinned items (Tom, 2026-12-26): a small row with how many lockpicks, potions and so on the
// player carries. Nothing to do with the needs: no stages, no slots in Needs. This file only
// counts; Settings::Pinned holds the look and the layout, HudLayer::UpdatePinned draws the row.
namespace PinnedItems
{
	// New kinds go at the end. The key names in KINDS are what the ini and presets use.
	enum Kind : std::uint32_t
	{
		kLockpicks,
		kHealth,
		kMagicka,
		kStamina,
		kBlood,
		kPoisons,
		kResist,
		kCures,
		kBoosts,
		kInvisibility,
		kArrows,
		kSoulGems,
		kTorches,
		kGold,
		kKinds
	};

	struct KindInfo
	{
		const char*   key;    // in [Pinned] and sOrder
		const char*   name;   // in the menu
		const char*   help;
		const char*   art;    // Interface/NeedsWidget/icons/<art>.swf
		std::uint32_t color;  // the picture's own colour, never the stock's
		bool          show;   // on by default
		int           low;    // this kind's own limits by default; 0 = follows the row's
		int           medium;
	};
	const KindInfo& Info(std::uint32_t a_kind);

	constexpr int NONE_APPLIES = -1;  // nothing to count: no arrows equipped, or blood while not a vampire

	void Init();         // kDataLoaded: finds the forms and starts listening for items moving
	void MarkChanged();  // count again on the next Counts()

	// How many of each the player has. Counted again only when something moved in or out of the
	// inventory, or RECHECK_SECONDS have passed (a reload, a different arrow equipped).
	const std::array<int, kKinds>& Counts(float a_seconds, bool a_bloodForAll, bool a_bloodShown);
}
