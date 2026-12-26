#include "PinnedItems.h"

#include <unordered_map>

namespace PinnedItems
{
	namespace
	{
		using AV = RE::ActorValue;
		using Archetype = RE::EffectSetting::Archetype;
		using EffectFlag = RE::EffectSetting::EffectSettingData::Flag;

		constexpr float RECHECK_SECONDS = 2.0f;

		constexpr std::array<KindInfo, kKinds> KINDS{ {
			{ "Lockpicks", "Lockpicks", "Lockpicks you carry.", "pinned_lockpicks", 0xD9D0BE, true, 0, 0 },
			{ "Health", "Health potions", "Every potion that gives health back, from any mod. Fortify Health doesn't count.", "pinned_health", 0xE8483C, true, 0, 0 },
			{ "Magicka", "Magicka potions", "Every potion that gives magicka back, from any mod. Fortify Magicka doesn't count.", "pinned_magicka", 0x4F93FF, true, 0, 0 },
			{ "Stamina", "Stamina potions", "Every potion that gives stamina back, from any mod. Fortify Stamina doesn't count.", "pinned_stamina", 0x57C45C, true, 0, 0 },
			{ "Blood", "Blood potions", "Potions of Blood, for vampires. While this shows, they count here and not under Health potions.", "pinned_blood", 0xC2185B, true, 0, 0 },
			{ "Poisons", "Poisons", "Everything you can put on a weapon.", "pinned_poisons", 0xA66BE0, false, 0, 0 },
			{ "Resist", "Resistance potions", "Resist fire, frost, shock, magic, poison and disease.", "pinned_resist", 0x5CC8C4, false, 0, 0 },
			{ "Cures", "Cures", "Potions that cure disease or poison.", "pinned_cures", 0xF1EFE6, false, 0, 0 },
			{ "Boosts", "Boosts", "Potions that raise something for a while: fortify, regeneration, carry weight.", "pinned_boosts", 0xF0C25A, false, 0, 0 },
			{ "Invisibility", "Invisibility potions", nullptr, "pinned_invisibility", 0x9DB4CC, false, 0, 0 },
			{ "Arrows", "Arrows or bolts", "The kind you have equipped. Nothing shows while none are.", "pinned_arrows", 0xCDAA7D, false, 15, 50 },
			{ "SoulGems", "Filled soul gems", nullptr, "pinned_soulgems", 0x8F7BFF, false, 0, 0 },
			{ "Torches", "Torches", nullptr, "pinned_torches", 0xFF9A3C, false, 0, 0 },
			{ "Gold", "Gold", nullptr, "pinned_gold", 0xF5C542, false, 100, 1000 },
		} };

		RE::TESForm*         lockpick = nullptr;
		RE::TESForm*         gold = nullptr;
		RE::TESForm*         falmerBlood = nullptr;   // the quest elixir: "blood" in the name, not a vampire's drink
		RE::TESForm*         bloodPotion = nullptr;   // Dawnguard's Potion of Blood
		RE::EffectSetting*   bloodEffect = nullptr;   // and the effect that feeds a vampire, which mods' own blood reuses
		RE::BGSKeyword*      vampire = nullptr;
		std::atomic<bool>    changed{ true };
		float                sinceCount = 0.0f;
		std::array<int, kKinds> counts{};
		std::unordered_map<RE::FormID, std::uint32_t> logged;  // each potion is named in the log once, with the kinds it was put in

		constexpr std::uint32_t Bit(Kind a_kind) { return 1u << a_kind; }

		class ItemWatch : public RE::BSTEventSink<RE::TESContainerChangedEvent>
		{
		public:
			static ItemWatch* Get()
			{
				static ItemWatch watch;
				return &watch;
			}
			RE::BSEventNotifyControl ProcessEvent(const RE::TESContainerChangedEvent* a_event, RE::BSTEventSource<RE::TESContainerChangedEvent>*) override
			{
				constexpr RE::FormID PLAYER = 0x14;
				if (a_event && (a_event->oldContainer == PLAYER || a_event->newContainer == PLAYER)) {
					changed = true;  // may come from another thread: only a note, the count happens in the widget's update
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		bool IsResistance(AV a_av)
		{
			return a_av == AV::kPoisonResist || a_av == AV::kResistFire || a_av == AV::kResistShock || a_av == AV::kResistFrost ||
			       a_av == AV::kResistMagic || a_av == AV::kResistDisease;
		}

		// The one value a restore gives back, or none.
		std::uint32_t RestoreBit(AV a_av)
		{
			return a_av == AV::kHealth ? Bit(kHealth) : a_av == AV::kMagicka ? Bit(kMagicka) : a_av == AV::kStamina ? Bit(kStamina) : 0u;
		}

		// Which kinds a potion belongs to, by what its effects do and never by a list, so modded and
		// home-made ones count (Tom). Vanilla's restore effects are ValueModifier, Apothecary's are
		// PeakValueModifier over 10 s; what tells a restore from a fortify is Recover, the flag that
		// takes the value away again when the effect ends.
		std::uint32_t Classify(RE::AlchemyItem* a_item)
		{
			if (a_item->IsPoison()) {
				return Bit(kPoisons);
			}
			std::uint32_t kinds = 0;
			std::uint32_t scripted = 0;  // restores of size 0: only a label, unless a script does the healing
			bool          script = false;
			bool          blood = a_item == bloodPotion;
			for (const auto* effect : a_item->effects) {
				const auto* base = effect ? effect->baseEffect : nullptr;
				if (!base) {
					continue;
				}
				blood |= bloodEffect && base == bloodEffect;
				const auto type = base->data.archetype;
				script |= type == Archetype::kScript;
				if (type == Archetype::kCureDisease || type == Archetype::kCurePoison) {
					kinds |= Bit(kCures);
				} else if (type == Archetype::kInvisibility) {
					kinds |= Bit(kInvisibility);
				}
				const bool dual = type == Archetype::kDualValueModifier;
				if ((type != Archetype::kValueModifier && type != Archetype::kPeakValueModifier && !dual) ||
					base->data.flags.any(EffectFlag::kDetrimental)) {
					continue;
				}
				const bool recovers = base->data.flags.any(EffectFlag::kRecover);
				if (effect->effectItem.magnitude <= 0.0f) {
					scripted |= recovers ? 0u : RestoreBit(base->data.primaryAV);
					continue;
				}
				for (const auto av : { base->data.primaryAV, dual ? base->data.secondaryAV : AV::kNone }) {
					if (av == AV::kNone) {
						continue;
					}
					if (IsResistance(av)) {
						kinds |= Bit(kResist);
					} else if (const auto restores = RestoreBit(av); restores && !recovers) {
						kinds |= restores;
					} else if (recovers && av != AV::kWaterBreathing && av != AV::kWaterWalking && av != AV::kInvisibility && av != AV::kNightEye) {
						kinds |= Bit(kBoosts);
					}
				}
			}
			// GORE's Healing Flask heals by script and carries Restore Health at size 0 (seen in game 2026-12-26).
			if (script) {
				kinds |= scripted;
			}
			// A mod's blood with an effect of its own: only the name gives it away.
			if (!blood && a_item != falmerBlood && (script || (kinds & Bit(kHealth)))) {
				std::string name = a_item->GetFullName() ? a_item->GetFullName() : "";
				std::ranges::transform(name, name.begin(), [](unsigned char c) { return static_cast<char>(c >= 'A' && c <= 'Z' ? c + 32 : c); });
				// Not Falmer Blood Elixir: other mods carry copies of the quest item (seen in game 2026-12-26).
				blood = name.find("blood") != std::string::npos && name.find("falmer") == std::string::npos;
			}
			if (blood) {
				return kinds | Bit(kBlood);
			}
			// Food heals too, but it isn't what anyone reaches for in a fight.
			return a_item->IsFood() ? 0u : kinds;
		}

		int FilledGems(const RE::InventoryEntryData* a_entry, RE::TESSoulGem* a_gem, int a_count)
		{
			if (a_gem->GetContainedSoul() != RE::SOUL_LEVEL::kNone) {
				return a_count;
			}
			int filled = 0;
			if (a_entry && a_entry->extraLists) {
				for (auto* list : *a_entry->extraLists) {
					const auto* soul = list ? list->GetByType<RE::ExtraSoul>() : nullptr;
					if (soul && soul->GetContainedSoul() != RE::SOUL_LEVEL::kNone) {
						filled += (std::max)(1, static_cast<int>(list->GetCount()));
					}
				}
			}
			return (std::min)(filled, a_count);
		}

		void Count(bool a_bloodForAll, bool a_bloodShown)
		{
			auto* player = RE::PlayerCharacter::GetSingleton();
			auto* changes = player ? player->GetInventoryChanges(true) : nullptr;
			if (!player || !changes || !changes->entryList) {
				return;  // keep the last counts
			}
			// What the player's own record starts with, plus every change since. Walked by hand:
			// CommonLib's GetInventory asserts on a save with an item listed twice (2.3.0).
			struct Held
			{
				int                           count{ 0 };
				const RE::InventoryEntryData* entry{ nullptr };
			};
			std::unordered_map<RE::TESBoundObject*, Held> held;
			if (auto* container = player->GetContainer()) {
				container->ForEachContainerObject([&](RE::ContainerObject& a_object) {
					if (a_object.obj && !a_object.obj->Is(RE::FormType::LeveledItem)) {
						held[a_object.obj].count += a_object.count;
					}
					return RE::BSContainer::ForEachResult::kContinue;
				});
			}
			for (const auto* entry : *changes->entryList) {
				if (entry && entry->object) {
					auto& h = held[entry->object];
					h.count += entry->countDelta;
					h.entry = entry;
				}
			}

			std::array<int, kKinds> next{};
			const auto*             ammo = player->GetCurrentAmmo();
			const bool              countBlood = a_bloodShown && (a_bloodForAll || (vampire && player->HasKeyword(vampire)));
			for (const auto& [object, h] : held) {
				if (h.count <= 0) {
					continue;
				}
				if (object == lockpick) {
					next[kLockpicks] += h.count;
				} else if (object == gold) {
					next[kGold] += h.count;
				} else if (object == ammo) {
					next[kArrows] += h.count;
				} else if (auto* potion = object->As<RE::AlchemyItem>()) {
					auto kinds = Classify(potion);
					if (logged.try_emplace(potion->GetFormID(), kinds).second) {
						std::string in;
						for (std::uint32_t k = 0; k < kKinds; ++k) {
							if (kinds & (1u << k)) {
								in += in.empty() ? KINDS[k].key : std::string(", ") + KINDS[k].key;
							}
						}
						logs::info("pinned: {:08X} {} x{}: {}", potion->GetFormID(), potion->GetFullName() ? potion->GetFullName() : "", h.count, in.empty() ? "not counted" : in);
					}
					if (kinds & Bit(kBlood)) {
						kinds = countBlood ? Bit(kBlood) : kinds & ~Bit(kBlood);
					}
					for (std::uint32_t k = 0; k < kKinds; ++k) {
						if (kinds & (1u << k)) {
							next[k] += h.count;
						}
					}
				} else if (auto* gem = object->As<RE::TESSoulGem>()) {
					next[kSoulGems] += FilledGems(h.entry, gem, h.count);
				} else if (const auto* light = object->As<RE::TESObjectLIGH>()) {
					if (light->CanBeCarried() && light->data.time > 0) {
						next[kTorches] += h.count;  // burns out, so a torch; a lantern to wear doesn't
					}
				}
			}
			if (!ammo) {
				next[kArrows] = NONE_APPLIES;
			}
			if (!countBlood) {
				next[kBlood] = NONE_APPLIES;
			}
			if (next != counts) {
				std::string line;
				for (std::uint32_t k = 0; k < kKinds; ++k) {
					line += std::format("{}{} {}", k ? ", " : "", KINDS[k].key, next[k]);
				}
				logs::info("pinned counts: {}", line);
				counts = next;
			}
		}
	}

	const KindInfo& Info(std::uint32_t a_kind)
	{
		return KINDS[(std::min)(a_kind, static_cast<std::uint32_t>(kKinds - 1))];
	}

	void Init()
	{
		auto* data = RE::TESDataHandler::GetSingleton();
		lockpick = RE::TESForm::LookupByID(0x0000000A);
		gold = RE::TESForm::LookupByID(0x0000000F);
		falmerBlood = RE::TESForm::LookupByID(0x00076F17);
		vampire = RE::TESForm::LookupByID<RE::BGSKeyword>(0x000A82BB);
		bloodPotion = data->LookupForm(0x018EF3, "Dawnguard.esm");
		bloodEffect = data->LookupForm<RE::EffectSetting>(0x018EF4, "Dawnguard.esm");
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESContainerChangedEvent>(ItemWatch::Get());
		}
		logs::info("pinned items: lockpick {}, gold {}, blood potion {}, blood effect {}, vampire keyword {}", lockpick != nullptr, gold != nullptr,
			bloodPotion != nullptr, bloodEffect != nullptr, vampire != nullptr);
	}

	void MarkChanged()
	{
		changed = true;
	}

	const std::array<int, kKinds>& Counts(float a_seconds, bool a_bloodForAll, bool a_bloodShown)
	{
		sinceCount += a_seconds;
		if (changed.exchange(false) || sinceCount >= RECHECK_SECONDS) {
			sinceCount = 0.0f;
			Count(a_bloodForAll, a_bloodShown);
		}
		return counts;
	}
}
