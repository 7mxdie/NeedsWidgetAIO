#include "Settings.h"

#include "Styles.h"

#include "Extras.h"

#include <fstream>
#include <sstream>

namespace Settings
{
	namespace
	{
		// Where each icon sits in Free if the defaults file says nothing: a row above
		// the bottom right corner. By need id; thirst and wetness (TEST7) go on the left,
		// and extra icons further left again, 14 to a row, then a row above (their own
		// file can say otherwise).
		constexpr std::array<float, Needs::kBuiltInCount> DEFAULT_X{ 76.0f, 80.0f, 84.0f, 88.0f, 92.0f, 96.0f, 72.0f, 68.0f, 64.0f, 60.0f };
		constexpr std::uint32_t                           EXTRAS_PER_ROW = 14;

		float DefaultX(std::uint32_t a_id)
		{
			return a_id < Needs::kBuiltInCount ? DEFAULT_X[a_id] : 56.0f - 4.0f * static_cast<float>((a_id - Needs::kBuiltInCount) % EXTRAS_PER_ROW);
		}

		float DefaultY(std::uint32_t a_id)
		{
			return a_id < Needs::kBuiltInCount ? Icon{}.y : Icon{}.y - 8.0f * static_cast<float>((a_id - Needs::kBuiltInCount) / EXTRAS_PER_ROW);
		}

		// Stage colours, best (0) to worst (5). The worst is a bright red, not a dark
		// one: it is the state that most needs seeing, and dark red sank into the
		// dark frame on the comparison sheet.
		constexpr std::array<std::uint32_t, 6> BONE_TO_RED{ 0xECE9E2, 0xE8DDB0, 0xE8C870, 0xE8A060, 0xD9503F, 0xFF2E1F };
		constexpr std::array<std::uint32_t, 6> GREEN_TO_RED{ 0x6FBF5A, 0xA9C94E, 0xE3C94A, 0xE8A060, 0xD9503F, 0xFF2E1F };
		// 3.0, for colour-blind players: no red against green, light to dark as well as blue to orange (Okabe-Ito hues).
		constexpr std::array<std::uint32_t, 6> BLUE_TO_ORANGE{ 0xE9F0F6, 0xA9D1F0, 0x56B4E9, 0xF0C060, 0xE69F00, 0xFF6A00 };

		std::mutex                      lock;
		std::array<Icon, Needs::kCount> current;
		std::array<Icon, Needs::kCount> saved;
		std::array<Icon, Needs::kCount> defaults;
		General                         currentGeneral;
		General                         savedGeneral;
		General                         defaultGeneral;
		Style                           style;
		std::vector<Preset>             presets;
		std::atomic<bool>               dirty{ true };
		float                           anchorX{ 86.0f };  // middle of the default layout: the group scales about it
		float                           anchorY{ 87.0f };
		std::atomic<std::int64_t>       lastEdit{ 0 };     // steady clock, milliseconds

		constexpr std::int64_t EDITING_FOR_MS = 500;  // a page counts as open this long after it last drew

		std::int64_t NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		// Pinned the first time it's asked (kPostLoad, game folder as the working folder).
		// Worked out on every call, a plugin or dialog that moves the working folder later
		// sent Save somewhere else, and the layout was gone after a restart (fuqdupd, 2.3.0).
		std::filesystem::path PluginDir()
		{
			static const auto dir = std::filesystem::absolute("Data/SKSE/Plugins");
			return dir;
		}

		std::wstring DefaultsPath() { return (PluginDir() / "NeedsWidget.ini").wstring(); }
		std::filesystem::path PresetDir() { return PluginDir() / "NeedsWidget" / "Presets"; }
		std::wstring CustomPath() { return (PluginDir() / "NeedsWidget_Custom.ini").wstring(); }

		std::wstring Wide(std::string_view a_ascii)
		{
			return std::wstring(a_ascii.begin(), a_ascii.end());
		}

		std::wstring ReadString(const std::wstring& a_file, const std::wstring& a_section, const wchar_t* a_key)
		{
			wchar_t buf[1024]{};
			GetPrivateProfileStringW(a_section.c_str(), a_key, L"", buf, 1024, a_file.c_str());
			std::wstring s(buf);
			if (const auto semicolon = s.find(L';'); semicolon != std::wstring::npos) {
				s.erase(semicolon);  // a comment after the value
			}
			while (!s.empty() && iswspace(s.back())) {
				s.pop_back();
			}
			return s;
		}

		float ReadFloat(const std::wstring& a_file, const std::wstring& a_section, const wchar_t* a_key, float a_fallback)
		{
			const auto s = ReadString(a_file, a_section, a_key);
			if (s.empty()) {
				return a_fallback;
			}
			// Not stof: that follows the C locale, which another plugin can switch to one
			// with a decimal comma. Files an older build wrote that way still read.
			std::string ascii;
			for (const wchar_t c : s) {
				ascii.push_back(c == L',' ? '.' : c < 128 ? static_cast<char>(c) : '?');
			}
			float value = a_fallback;
			const auto* first = ascii.data();
			while (first < ascii.data() + ascii.size() && *first == '+') {
				++first;
			}
			const auto [end, ec] = std::from_chars(first, ascii.data() + ascii.size(), value);
			return ec == std::errc() && end != first ? value : a_fallback;
		}

		bool ReadBool(const std::wstring& a_file, const std::wstring& a_section, const wchar_t* a_key, bool a_fallback)
		{
			return ReadFloat(a_file, a_section, a_key, a_fallback ? 1.0f : 0.0f) != 0.0f;
		}

		std::uint32_t ReadColor(const std::wstring& a_file, const std::wstring& a_section, const wchar_t* a_key, std::uint32_t a_fallback)
		{
			const auto s = ReadString(a_file, a_section, a_key);
			if (s.empty()) {
				return a_fallback;
			}
			try {
				return static_cast<std::uint32_t>(std::stoul(s, nullptr, 16)) & 0xFFFFFF;
			} catch (...) {
				return a_fallback;
			}
		}

		std::string ReadName(const std::wstring& a_file, const wchar_t* a_key, const std::string& a_fallback)
		{
			const auto s = ReadString(a_file, L"Style", a_key);
			if (s.empty()) {
				return a_fallback;
			}
			std::string out;
			for (const auto c : s) {
				out += static_cast<char>(c < 128 ? c : '_');
			}
			return out;
		}

		Icon ReadIcon(const std::wstring& a_file, const std::wstring& section, const Icon& a_fallback)
		{
			Icon i;
			i.x = ReadFloat(a_file, section, L"fPosX", a_fallback.x);
			i.y = ReadFloat(a_file, section, L"fPosY", a_fallback.y);
			i.size = ReadFloat(a_file, section, L"fSize", a_fallback.size);
			i.opacity = ReadFloat(a_file, section, L"fOpacity", a_fallback.opacity);
			i.enabled = ReadBool(a_file, section, L"bEnabled", a_fallback.enabled);
			i.showNumber = ReadBool(a_file, section, L"bShowNumber", a_fallback.showNumber);
			i.hideWhenFine = ReadBool(a_file, section, L"bHideWhenFine", a_fallback.hideWhenFine);
			i.hideFromStage = ReadBool(a_file, section, L"bHideFromStage", a_fallback.hideFromStage);
			i.numberX = ReadFloat(a_file, section, L"fNumberX", a_fallback.numberX);
			i.numberY = ReadFloat(a_file, section, L"fNumberY", a_fallback.numberY);
			i.fineUpTo = std::clamp(static_cast<int>(ReadFloat(a_file, section, L"iFineUpTo", static_cast<float>(a_fallback.fineUpTo))), -1, 5);
			i.where = std::clamp(static_cast<int>(ReadFloat(a_file, section, L"iWhere", static_cast<float>(a_fallback.where))), 0, 2);
			i.group = std::clamp(static_cast<int>(ReadFloat(a_file, section, L"iGroup", static_cast<float>(a_fallback.group))), 0, 2);
			i.colors = std::clamp(static_cast<int>(ReadFloat(a_file, section, L"iColors", static_cast<float>(a_fallback.colors))), -1, 4);
			for (std::size_t k = 0; k < i.ownColors.size(); ++k) {
				i.ownColors[k] = ReadColor(a_file, section, std::format(L"sStage{}Color", k).c_str(), a_fallback.ownColors[k]);
			}
			i.fadeStill = ReadBool(a_file, section, L"bFadeStill", a_fallback.fadeStill);
			i.fadeTo = std::clamp(ReadFloat(a_file, section, L"fFadeTo", a_fallback.fadeTo), 0.0f, 100.0f);
			i.fadeAfter = std::clamp(ReadFloat(a_file, section, L"fFadeAfter", a_fallback.fadeAfter), 1.0f, 600.0f);
			i.pictureEachStage = ReadBool(a_file, section, L"bPictureEachStage", a_fallback.pictureEachStage);
			for (std::size_t k = 0; k < i.stageArt.size(); ++k) {
				i.stageArt[k] = a_fallback.stageArt[k];
				if (const auto s = ReadString(a_file, section, std::format(L"sStage{}Picture", k).c_str()); !s.empty()) {
					i.stageArt[k].clear();
					for (const auto c : s) {
						i.stageArt[k] += static_cast<char>(c < 128 ? c : '_');
					}
					if (i.stageArt[k] == "-") {
						i.stageArt[k].clear();  // written for the icon's own over a default that names another
					}
				}
			}
			i.art = a_fallback.art;
			if (const auto s = ReadString(a_file, section, L"sArt"); !s.empty()) {
				i.art.clear();
				for (const auto c : s) {
					i.art += static_cast<char>(c < 128 ? c : '_');
				}
				if (i.art == "-") {
					i.art.clear();  // written for the icon's own over a default that names another
				}
			}
			i.source = a_fallback.source;
			if (const auto s = ReadString(a_file, section, L"sSource"); !s.empty()) {
				i.source.clear();
				for (const auto c : s) {
					i.source += static_cast<char>(c < 128 ? c : '_');
				}
				if (i.source == "-") {
					i.source.clear();  // written for Automatic over a default that names a mod
				}
			}
			return i;
		}

		Icon ReadIcon(const std::wstring& a_file, Needs::Id a_id, const Icon& a_fallback)
		{
			return Needs::Used(a_id) ? ReadIcon(a_file, Wide(Needs::Name(a_id)), a_fallback) : a_fallback;
		}

		std::string Narrow(const std::wstring& a_ascii)
		{
			std::string out;
			for (const auto c : a_ascii) {
				out += static_cast<char>(c < 128 ? c : '_');
			}
			return out;
		}

		std::wstring Trimmed(std::wstring a_text)
		{
			while (!a_text.empty() && iswspace(a_text.back())) {
				a_text.pop_back();
			}
			while (!a_text.empty() && iswspace(a_text.front())) {
				a_text.erase(a_text.begin());
			}
			return a_text;
		}

		// sOrder = 9,0,6,1,7,2,8,3,4,5 (0 Hunger, 1 Cold, 2 Fatigue, 3 Stress, 4 Dirt
		// and Blood, 5 Encumbrance, 6 Thirst, 7 Wetness, 8 Vitality, 9 Disease), with
		// extra icons by name: 9,Arousal,0,... Their slot number can change as addons
		// come and go; their name can't. Unknown entries and repeats are skipped. An
		// extra icon the list leaves out goes at the start, out at the free end of a
		// row that starts from the right (the default); a built-in need it leaves out
		// goes on the end in the fallback's order, so a preset written before a need
		// was added still loads.
		std::array<int, Needs::kCount> ReadOrder(const std::wstring& a_file, const std::array<int, Needs::kCount>& a_fallback)
		{
			const auto text = ReadString(a_file, L"General", L"sOrder");
			if (text.empty()) {
				return a_fallback;
			}
			std::vector<int>                listed;
			std::array<bool, Needs::kCount> seen{};
			std::wstringstream              in(text);
			std::wstring                    item;
			while (std::getline(in, item, L',')) {
				item = Trimmed(item);
				if (item.empty()) {
					continue;
				}
				int id = -1;
				if (std::iswdigit(item.front())) {
					try {
						id = std::stoi(item);
					} catch (...) {
					}
					if (id >= static_cast<int>(Needs::kBuiltInCount)) {
						id = -1;  // extra icons are never saved by number
					}
				} else if (const auto extra = Extras::Find(Narrow(item))) {
					id = static_cast<int>(*extra);
				}
				if (id >= 0 && !seen[id]) {
					seen[id] = true;
					listed.push_back(id);
				}
			}
			std::array<int, Needs::kCount> order{};
			std::size_t                    n = 0;
			for (const auto id : a_fallback) {
				if (!seen[id] && Needs::IsExtra(static_cast<Needs::Id>(id))) {
					seen[id] = true;
					order[n++] = id;
				}
			}
			for (const auto id : listed) {
				order[n++] = id;
			}
			for (const auto id : a_fallback) {
				if (!seen[id]) {
					seen[id] = true;
					order[n++] = id;
				}
			}
			return order;
		}

		std::wstring OrderText(const std::array<int, Needs::kCount>& a_order)
		{
			std::wstring out;
			for (const auto id : a_order) {
				const auto need = static_cast<Needs::Id>(id);
				if (!Needs::Used(need)) {
					continue;  // an empty extra slot
				}
				if (!out.empty()) {
					out += L',';
				}
				out += Needs::IsExtra(need) ? Wide(Needs::Name(need)) : std::to_wstring(id);
			}
			return out;
		}

		// [Pinned] (4.0). sOrder is a list of the kinds' names; one it leaves out keeps its usual place at the end.
		Pinned ReadPinned(const std::wstring& a_file, const Pinned& a_fallback)
		{
			const std::wstring s = L"Pinned";
			Pinned             p = a_fallback;
			const auto         whole = [&](const wchar_t* a_key, int a_old, int a_min, int a_max) {
				return std::clamp(static_cast<int>(ReadFloat(a_file, s, a_key, static_cast<float>(a_old))), a_min, a_max);
			};
			p.show = ReadBool(a_file, s, L"bShow", p.show);
			p.x = std::clamp(ReadFloat(a_file, s, L"fPosX", p.x), 0.0f, 100.0f);
			p.y = std::clamp(ReadFloat(a_file, s, L"fPosY", p.y), 0.0f, 100.0f);
			p.size = std::clamp(ReadFloat(a_file, s, L"fSize", p.size), 20.0f, 300.0f);
			p.opacity = std::clamp(ReadFloat(a_file, s, L"fOpacity", p.opacity), 0.0f, 100.0f);
			p.column = ReadBool(a_file, s, L"bColumn", p.column);
			p.grow = whole(L"iGrow", p.grow, 0, 2);
			p.spacing = std::clamp(ReadFloat(a_file, s, L"fSpacing", p.spacing), 0.0f, 300.0f);
			p.frame = ReadBool(a_file, s, L"bFrame", p.frame);
			p.numberPlace = whole(L"iNumberPlace", p.numberPlace, 0, 2);
			p.numberSize = std::clamp(ReadFloat(a_file, s, L"fNumberSize", p.numberSize), 50.0f, 400.0f);
			p.when = whole(L"iWhen", p.when, 0, 1);
			p.showFor = std::clamp(ReadFloat(a_file, s, L"fShowFor", p.showFor), 1.0f, 60.0f);
			p.hideInCombat = ReadBool(a_file, s, L"bHideInCombat", p.hideInCombat);
			p.hideNone = ReadBool(a_file, s, L"bHideNone", p.hideNone);
			p.dimNone = ReadBool(a_file, s, L"bDimNone", p.dimNone);
			p.colorPictures = ReadBool(a_file, s, L"bColorPictures", p.colorPictures);
			p.colorNumbers = ReadBool(a_file, s, L"bColorNumbers", p.colorNumbers);
			p.low = whole(L"iLowUpTo", p.low, 1, 99999);
			p.medium = (std::max)(p.low, whole(L"iMediumUpTo", p.medium, 1, 99999));
			p.stockColors = { ReadColor(a_file, s, L"sHighColor", p.stockColors[0]), ReadColor(a_file, s, L"sMediumColor", p.stockColors[1]),
				ReadColor(a_file, s, L"sLowColor", p.stockColors[2]), ReadColor(a_file, s, L"sNoneColor", p.stockColors[3]) };
			p.blood = whole(L"iBloodFor", p.blood, 0, 1);
			for (std::uint32_t k = 0; k < PinnedItems::kKinds; ++k) {
				auto&      item = p.items[k];
				const auto key = Wide(PinnedItems::Info(k).key);
				item.show = ReadBool(a_file, s, (L"b" + key).c_str(), item.show);
				item.ownLevels = ReadBool(a_file, s, (L"b" + key + L"OwnLimits").c_str(), item.ownLevels);
				item.low = whole((L"i" + key + L"LowUpTo").c_str(), item.low, 1, 99999);
				item.medium = (std::max)(item.low, whole((L"i" + key + L"MediumUpTo").c_str(), item.medium, 1, 99999));
				item.color = ReadColor(a_file, s, (L"s" + key + L"Color").c_str(), item.color);
				if (const auto art = ReadString(a_file, s, (L"s" + key + L"Picture").c_str()); !art.empty()) {
					item.art = art == L"-" ? std::string() : std::filesystem::path(art).string();
				}
			}
			if (const auto text = ReadString(a_file, s, L"sOrder"); !text.empty()) {
				std::array<bool, PinnedItems::kKinds> seen{};
				std::vector<int>                      order;
				std::wstringstream                    in(text);
				std::wstring                          name;
				const auto                            add = [&](std::uint32_t a_kind) {
					if (!seen[a_kind]) {
						seen[a_kind] = true;
						order.push_back(static_cast<int>(a_kind));
					}
				};
				while (std::getline(in, name, L',')) {
					for (std::uint32_t k = 0; k < PinnedItems::kKinds; ++k) {
						if (_wcsicmp(name.c_str(), Wide(PinnedItems::Info(k).key).c_str()) == 0) {
							add(k);
						}
					}
				}
				for (const auto k : a_fallback.order) {
					add(static_cast<std::uint32_t>(k));
				}
				std::ranges::copy(order, p.order.begin());
			}
			return p;
		}

		// Whether a file says anything about the row at all.
		bool HasPinned(const std::wstring& a_file)
		{
			wchar_t buf[8]{};
			return GetPrivateProfileSectionW(L"Pinned", buf, 8, a_file.c_str()) > 0;
		}

		// 4.1: a file from before bLine2WithFirst. One that puts the second row somewhere keeps it there. Every
		// save since 3.0 wrote the place, though, so the old built-in one with no icon in the row says nothing.
		bool ReadLine2WithFirst(const std::wstring& a_file, const General& a_fallback)
		{
			if (!ReadString(a_file, L"General", L"bLine2WithFirst").empty()) {
				return ReadBool(a_file, L"General", L"bLine2WithFirst", a_fallback.line2WithFirst);
			}
			if (ReadString(a_file, L"General", L"fLine2PosX").empty() && ReadString(a_file, L"General", L"fLine2PosY").empty()) {
				return a_fallback.line2WithFirst;
			}
			const float x = ReadFloat(a_file, L"General", L"fLine2PosX", 4.0f);
			const float y = ReadFloat(a_file, L"General", L"fLine2PosY", 87.0f);
			// The bottom right spot the Vel'dun preset (3.1 to 4.0) and Vel'dun for GTS put Plan or Perish's row in
			// came with a file, nobody chose it. The row sits on the first there too, so no other mod has to change.
			if (std::abs(x - 80.551f) < 0.01f && std::abs(y - 83.739f) < 0.01f) {
				return a_fallback.line2WithFirst;
			}
			if (std::abs(x - 4.0f) > 0.01f || std::abs(y - 87.0f) > 0.01f || ReadFloat(a_file, L"General", L"iLine2FromFarEnd", -1.0f) >= 0.0f) {
				return false;
			}
			for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
				const auto need = static_cast<Needs::Id>(id);
				if (Needs::Used(need) && ReadFloat(a_file, Wide(Needs::Name(need)), L"iGroup", 0.0f) == 1.0f) {
					return false;
				}
			}
			return a_fallback.line2WithFirst;
		}

		General ReadGeneral(const std::wstring& a_file, const General& a_fallback)
		{
			General g;
			g.pinned = ReadPinned(a_file, a_fallback.pinned);
			g.showWidget = ReadBool(a_file, L"General", L"bShowWidget", a_fallback.showWidget);
			g.diseaseOrderCaught = ReadBool(a_file, L"General", L"bDiseasesInOrderCaught", a_fallback.diseaseOrderCaught);
			g.diseaseEach = ReadBool(a_file, L"General", L"bOneIconPerDisease", a_fallback.diseaseEach);
			g.diseaseArt = a_fallback.diseaseArt;
			{
				// key=value pairs, each ending in a nul, the list in two (GetPrivateProfileSection).
				std::vector<wchar_t> buf(32767);
				const auto           n = GetPrivateProfileSectionW(L"DiseasePictures", buf.data(), static_cast<DWORD>(buf.size()), a_file.c_str());
				for (std::size_t at = 0; at < n && buf[at];) {
					const std::wstring line(buf.data() + at);
					at += line.size() + 1;
					const auto eq = line.find(L'=');
					if (eq == std::wstring::npos || line.starts_with(L";")) {
						continue;
					}
					const auto ascii = [](std::wstring_view a_text) {
						std::string out;
						for (const auto ch : a_text) {
							out += static_cast<char>(ch < 128 ? ch : '_');
						}
						while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) {
							out.pop_back();
						}
						while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) {
							out.erase(0, 1);
						}
						return out;
					};
					const auto key = ascii(std::wstring_view(line).substr(0, eq));
					auto       value = ascii(std::wstring_view(line).substr(eq + 1));
					if (const auto semicolon = value.find(';'); semicolon != std::string::npos) {
						value.erase(semicolon);
						while (!value.empty() && std::isspace(static_cast<unsigned char>(value.back()))) {
							value.pop_back();
						}
					}
					if (key.empty()) {
						continue;
					}
					if (value.empty() || value == "-") {
						g.diseaseArt.erase(key);
					} else {
						g.diseaseArt[key] = value;
					}
				}
			}
			g.styleOffered = ReadBool(a_file, L"General", L"bStyleOffered", a_fallback.styleOffered);
			const auto look = static_cast<int>(ReadFloat(a_file, L"General", L"iLook", static_cast<float>(a_fallback.look)));
			g.look = static_cast<Look>(std::clamp(look, 0, 3));
			g.style = a_fallback.style;
			if (const auto s = ReadString(a_file, L"General", L"sStyle"); !s.empty()) {
				g.style.clear();
				for (const auto ch : s) {
					if (!iswspace(ch) || !g.style.empty()) {
						g.style += static_cast<char>(ch < 128 ? ch : '_');
					}
				}
				if (g.style == "-") {
					g.style.clear();  // written for Ring, Bar, Icon only or Fill over a default that names a style
				}
			}
			g.tintArt = ReadBool(a_file, L"General", L"bTintIcons", a_fallback.tintArt);
			const auto colors = static_cast<int>(ReadFloat(a_file, L"General", L"iColorScheme", static_cast<float>(a_fallback.colors)));
			g.colors = static_cast<ColorScheme>(std::clamp(colors, 0, 4));
			g.pulseWorst = ReadBool(a_file, L"General", L"bPulseWorst", a_fallback.pulseWorst);
			g.numbersAbove = ReadBool(a_file, L"General", L"bNumbersAbove", a_fallback.numbersAbove);
			g.numberSize = std::clamp(ReadFloat(a_file, L"General", L"fNumberSize", a_fallback.numberSize), 50.0f, 400.0f);
			g.numberGap = std::clamp(ReadFloat(a_file, L"General", L"fNumberGap", a_fallback.numberGap), -60.0f, 60.0f);
			g.numberAlign = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iNumberAlign", static_cast<float>(a_fallback.numberAlign))), 0, 2);
			g.numberX = std::clamp(ReadFloat(a_file, L"General", L"fNumberX", a_fallback.numberX), -200.0f, 200.0f);
			g.numberTint = ReadBool(a_file, L"General", L"bNumberTint", a_fallback.numberTint);
			g.numberEdge = ReadBool(a_file, L"General", L"bNumberEdge", a_fallback.numberEdge);
			g.numberShows = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iNumberShows", static_cast<float>(a_fallback.numberShows))), 0, 4);
			g.numberFont = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iNumberFont", static_cast<float>(a_fallback.numberFont))), 0, 5);
			g.numberCase = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iNumberCase", static_cast<float>(a_fallback.numberCase))), 0, 2);
			g.meterDrains = ReadBool(a_file, L"General", L"bMeterDrains", a_fallback.meterDrains);
			g.fadeWhenStill = ReadBool(a_file, L"General", L"bFadeWhenStill", a_fallback.fadeWhenStill);
			g.fadeAfter = std::clamp(ReadFloat(a_file, L"General", L"fFadeAfter", a_fallback.fadeAfter), 2.0f, 120.0f);
			g.keepBad = ReadBool(a_file, L"General", L"bKeepBadShown", a_fallback.keepBad);
			g.flashWorse = ReadBool(a_file, L"General", L"bFlashWorse", a_fallback.flashWorse);
			g.hotkey = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iHotkey", static_cast<float>(a_fallback.hotkey))), 0, 255);
			g.hotkeyMode = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iHotkeyMode", static_cast<float>(a_fallback.hotkeyMode))), 0, 1);  // 2 (hold to peek) parked, Tom TEST32
			g.groupSize = std::clamp(ReadFloat(a_file, L"General", L"fGroupSize", a_fallback.groupSize), 25.0f, 300.0f);
			g.groupX = std::clamp(ReadFloat(a_file, L"General", L"fGroupMoveX", a_fallback.groupX), -100.0f, 100.0f);
			g.groupY = std::clamp(ReadFloat(a_file, L"General", L"fGroupMoveY", a_fallback.groupY), -100.0f, 100.0f);
			const auto arrangement = static_cast<int>(ReadFloat(a_file, L"General", L"iArrangement", static_cast<float>(a_fallback.arrangement)));
			g.arrangement = static_cast<Arrangement>(std::clamp(arrangement, 0, 2));
			g.fromFarEnd = ReadBool(a_file, L"General", L"bFromFarEnd", a_fallback.fromFarEnd);
			g.lineX = std::clamp(ReadFloat(a_file, L"General", L"fLinePosX", a_fallback.lineX), 0.0f, 100.0f);
			g.lineY = std::clamp(ReadFloat(a_file, L"General", L"fLinePosY", a_fallback.lineY), 0.0f, 100.0f);
			g.spacing = std::clamp(ReadFloat(a_file, L"General", L"fSpacing", a_fallback.spacing), 0.0f, 200.0f);
			g.closeGaps = ReadBool(a_file, L"General", L"bCloseGaps", a_fallback.closeGaps);
			g.perLine = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iPerLine", static_cast<float>(a_fallback.perLine))), 0, static_cast<int>(Needs::kCount));
			g.wrapBefore = ReadBool(a_file, L"General", L"bWrapBefore", a_fallback.wrapBefore);
			g.lineGap = std::clamp(ReadFloat(a_file, L"General", L"fLineGap", a_fallback.lineGap), 0.0f, 200.0f);
			g.order = ReadOrder(a_file, a_fallback.order);
			g.worstFirst = ReadBool(a_file, L"General", L"bWorstFirst", a_fallback.worstFirst);
			g.maxShown = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iMaxShown", static_cast<float>(a_fallback.maxShown))), 0, static_cast<int>(Needs::kCount));
			g.growBad = std::clamp(ReadFloat(a_file, L"General", L"fGrowBad", a_fallback.growBad), 0.0f, 100.0f);
			g.hideInCombat = ReadBool(a_file, L"General", L"bHideInCombat", a_fallback.hideInCombat);
			g.hideWeaponDrawn = ReadBool(a_file, L"General", L"bHideWeaponDrawn", a_fallback.hideWeaponDrawn);
			g.hideMounted = ReadBool(a_file, L"General", L"bHideMounted", a_fallback.hideMounted);
			g.showInMenus = false;  // removed (Tom, TEST34: "that would get in the way"); bShowInMenus is not read
			g.flashBetter = ReadBool(a_file, L"General", L"bFlashBetter", a_fallback.flashBetter);
			g.callout = false;  // parked (Tom, TEST35: the dll sent it, log "callout: ...", but nothing showed in game); bStageCallout not read
			g.soundFrom = 0;  // the stage sound is parked (Tom, TEST32: no click heard); iSoundFrom is not read
			g.sound = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iSound", static_cast<float>(a_fallback.sound))), 0, 2);
			g.stagePips = ReadBool(a_file, L"General", L"bStagePips", a_fallback.stagePips);
			g.trend = ReadBool(a_file, L"General", L"bTrendArrow", a_fallback.trend);
			g.line2X = std::clamp(ReadFloat(a_file, L"General", L"fLine2PosX", a_fallback.line2X), 0.0f, 100.0f);
			g.line2FromFarEnd = std::clamp(static_cast<int>(ReadFloat(a_file, L"General", L"iLine2FromFarEnd", static_cast<float>(a_fallback.line2FromFarEnd))), -1, 2);
			g.line2WithFirst = ReadLine2WithFirst(a_file, a_fallback);
			g.line2Y = std::clamp(ReadFloat(a_file, L"General", L"fLine2PosY", a_fallback.line2Y), 0.0f, 100.0f);
			// TEST5 and earlier kept these under [Style] in the defaults file; a
			// reskin written then still works.
			for (std::size_t k = 0; k < g.customColors.size(); ++k) {
				const auto key = std::format(L"sStage{}Color", k);
				const auto old = ReadColor(a_file, L"Style", key.c_str(), a_fallback.customColors[k]);
				g.customColors[k] = ReadColor(a_file, L"General", key.c_str(), old);
			}
			return g;
		}

		Style ReadStyle(const std::wstring& a_file)
		{
			Style s;
			const Style d;
			const std::wstring section = L"Style";
			s.ringFrame = ReadName(a_file, L"sRingFrame", d.ringFrame);
			s.ringArtSize = ReadFloat(a_file, section, L"fRingArtSize", d.ringArtSize);
			s.ringArtY = ReadFloat(a_file, section, L"fRingArtY", d.ringArtY);
			s.ringRadius = ReadFloat(a_file, section, L"fRingRadius", d.ringRadius);
			s.ringWidth = ReadFloat(a_file, section, L"fRingWidth", d.ringWidth);
			s.ringLabelY = ReadFloat(a_file, section, L"fRingLabelY", d.ringLabelY);
			s.barFrame = ReadName(a_file, L"sBarFrame", d.barFrame);
			s.barArtSize = ReadFloat(a_file, section, L"fBarArtSize", d.barArtSize);
			s.barArtY = ReadFloat(a_file, section, L"fBarArtY", d.barArtY);
			s.barLeft = ReadFloat(a_file, section, L"fBarLeft", d.barLeft);
			s.barTop = ReadFloat(a_file, section, L"fBarTop", d.barTop);
			s.barLength = ReadFloat(a_file, section, L"fBarLength", d.barLength);
			s.barHeight = ReadFloat(a_file, section, L"fBarHeight", d.barHeight);
			s.barLabelY = ReadFloat(a_file, section, L"fBarLabelY", d.barLabelY);
			s.iconArtSize = ReadFloat(a_file, section, L"fIconArtSize", d.iconArtSize);
			s.iconArtY = ReadFloat(a_file, section, L"fIconArtY", d.iconArtY);
			s.iconLabelY = ReadFloat(a_file, section, L"fIconLabelY", d.iconLabelY);
			return s;
		}

		std::wstring Hex(std::uint32_t a_color)
		{
			wchar_t buf[16]{};
			swprintf_s(buf, L"%06X", a_color & 0xFFFFFF);
			return buf;
		}

		std::wstring Number(float a_value)
		{
			return std::format(L"{:.3f}", a_value);  // always a decimal point, whatever the locale
		}

		int writeFailures = 0;  // since the last Save or export started

		// Save builds the whole file here and writes it in one go. Through
		// WritePrivateProfileString, every write said it worked and yet no file was there
		// (2.3.0 and 2.4.0, on Windows and under Proton alike), while a preset export in
		// the same session worked. The custom file is the one read at start-up and then
		// deleted by Save, so something caching the profile functions in game is the
		// likely cause; outside the game the same calls work. This doesn't use them.
		struct PendingFile
		{
			std::wstring                                                                         file;
			std::vector<std::pair<std::wstring, std::vector<std::pair<std::wstring, std::wstring>>>> sections;
		};
		std::optional<PendingFile> pending;

		void Write(const std::wstring& a_file, const std::wstring& a_section, const wchar_t* a_key, const std::wstring& a_value)
		{
			if (pending && pending->file == a_file) {
				auto section = std::ranges::find_if(pending->sections, [&](const auto& s) { return _wcsicmp(s.first.c_str(), a_section.c_str()) == 0; });
				if (section == pending->sections.end()) {
					section = pending->sections.insert(pending->sections.end(), { a_section, {} });
				}
				auto key = std::ranges::find_if(section->second, [&](const auto& k) { return _wcsicmp(k.first.c_str(), a_key) == 0; });
				if (key == section->second.end()) {
					section->second.emplace_back(a_key, a_value);
				} else {
					key->second = a_value;
				}
				return;
			}
			if (!WritePrivateProfileStringW(a_section.c_str(), a_key, a_value.c_str(), a_file.c_str()) && writeFailures++ == 0) {
				logs::warn("could not write {} (Windows error {})", std::filesystem::path(a_file).string(), GetLastError());
			}
		}

		// Plain ANSI text, as WritePrivateProfileString itself writes a new file, so
		// GetPrivateProfileString reads it back the same. Written to a .tmp first and then
		// swapped in, so a failed write never leaves half a file behind.
		bool WritePending()
		{
			std::wstring text;
			for (const auto& [section, keys] : pending->sections) {
				text += std::format(L"[{}]\r\n", section);
				for (const auto& [key, value] : keys) {
					text += std::format(L"{}={}\r\n", key, value);
				}
				text += L"\r\n";
			}
			std::string bytes;
			if (!text.empty()) {
				const int n = WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
				bytes.resize(static_cast<std::size_t>(n));
				WideCharToMultiByte(CP_ACP, 0, text.c_str(), static_cast<int>(text.size()), bytes.data(), n, nullptr, nullptr);
			}
			const std::filesystem::path target(pending->file);
			auto                        temp = target;
			temp += L".tmp";
			{
				std::ofstream out(temp, std::ios::binary | std::ios::trunc);
				out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
				out.close();
				if (!out) {
					logs::warn("could not write {}", temp.string());
					return false;
				}
			}
			std::error_code ec;
			std::filesystem::rename(temp, target, ec);
			if (ec) {
				logs::warn("could not put {} in place: {}", target.string(), ec.message());
				std::filesystem::remove(temp, ec);
				return false;
			}
			std::ifstream in(target, std::ios::binary);
			const std::string back((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
			if (back != bytes) {
				logs::warn("{} reads back different from what was written ({} of {} bytes)", target.string(), back.size(), bytes.size());
				return false;
			}
			return true;
		}

		void WritePinned(const std::wstring& a_file, const Pinned& a_p)
		{
			const wchar_t* s = L"Pinned";
			const auto     flag = [&](const wchar_t* a_key, bool a_on) { Write(a_file, s, a_key, a_on ? L"1" : L"0"); };
			flag(L"bShow", a_p.show);
			Write(a_file, s, L"fPosX", Number(a_p.x));
			Write(a_file, s, L"fPosY", Number(a_p.y));
			Write(a_file, s, L"fSize", Number(a_p.size));
			Write(a_file, s, L"fOpacity", Number(a_p.opacity));
			flag(L"bColumn", a_p.column);
			Write(a_file, s, L"iGrow", std::to_wstring(a_p.grow));
			Write(a_file, s, L"fSpacing", Number(a_p.spacing));
			flag(L"bFrame", a_p.frame);
			Write(a_file, s, L"iNumberPlace", std::to_wstring(a_p.numberPlace));
			Write(a_file, s, L"fNumberSize", Number(a_p.numberSize));
			Write(a_file, s, L"iWhen", std::to_wstring(a_p.when));
			Write(a_file, s, L"fShowFor", Number(a_p.showFor));
			flag(L"bHideInCombat", a_p.hideInCombat);
			flag(L"bHideNone", a_p.hideNone);
			flag(L"bDimNone", a_p.dimNone);
			flag(L"bColorPictures", a_p.colorPictures);
			flag(L"bColorNumbers", a_p.colorNumbers);
			Write(a_file, s, L"iLowUpTo", std::to_wstring(a_p.low));
			Write(a_file, s, L"iMediumUpTo", std::to_wstring(a_p.medium));
			Write(a_file, s, L"sHighColor", Hex(a_p.stockColors[0]));
			Write(a_file, s, L"sMediumColor", Hex(a_p.stockColors[1]));
			Write(a_file, s, L"sLowColor", Hex(a_p.stockColors[2]));
			Write(a_file, s, L"sNoneColor", Hex(a_p.stockColors[3]));
			Write(a_file, s, L"iBloodFor", std::to_wstring(a_p.blood));
			std::wstring order;
			for (const auto k : a_p.order) {
				order += (order.empty() ? L"" : L",") + Wide(PinnedItems::Info(static_cast<std::uint32_t>(k)).key);
			}
			Write(a_file, s, L"sOrder", order);
			for (std::uint32_t k = 0; k < PinnedItems::kKinds; ++k) {
				const auto& item = a_p.items[k];
				const auto  key = Wide(PinnedItems::Info(k).key);
				flag((L"b" + key).c_str(), item.show);
				flag((L"b" + key + L"OwnLimits").c_str(), item.ownLevels);
				Write(a_file, s, (L"i" + key + L"LowUpTo").c_str(), std::to_wstring(item.low));
				Write(a_file, s, (L"i" + key + L"MediumUpTo").c_str(), std::to_wstring(item.medium));
				Write(a_file, s, (L"s" + key + L"Color").c_str(), Hex(item.color));
				Write(a_file, s, (L"s" + key + L"Picture").c_str(), item.art.empty() ? std::wstring(L"-") : Wide(item.art));
			}
		}

		void WriteGeneral(const std::wstring& a_file, const General& a_g)
		{
			WritePinned(a_file, a_g.pinned);
			Write(a_file, L"General", L"bShowWidget", a_g.showWidget ? L"1" : L"0");
			Write(a_file, L"General", L"bOneIconPerDisease", a_g.diseaseEach ? L"1" : L"0");
			for (const auto& [key, art] : a_g.diseaseArt) {
				Write(a_file, L"DiseasePictures", Wide(key).c_str(), Wide(art));
			}
			Write(a_file, L"General", L"bStyleOffered", a_g.styleOffered ? L"1" : L"0");
			Write(a_file, L"General", L"iLook", std::to_wstring(static_cast<int>(a_g.look)));
			Write(a_file, L"General", L"sStyle", a_g.style.empty() ? std::wstring(L"-") : Wide(a_g.style));
			Write(a_file, L"General", L"bTintIcons", a_g.tintArt ? L"1" : L"0");
			Write(a_file, L"General", L"iColorScheme", std::to_wstring(static_cast<int>(a_g.colors)));
			Write(a_file, L"General", L"bPulseWorst", a_g.pulseWorst ? L"1" : L"0");
			Write(a_file, L"General", L"bNumbersAbove", a_g.numbersAbove ? L"1" : L"0");
			Write(a_file, L"General", L"fNumberSize", Number(a_g.numberSize));
			Write(a_file, L"General", L"fNumberGap", Number(a_g.numberGap));
			Write(a_file, L"General", L"fNumberX", Number(a_g.numberX));
			Write(a_file, L"General", L"iNumberAlign", std::to_wstring(a_g.numberAlign));
			Write(a_file, L"General", L"bNumberTint", a_g.numberTint ? L"1" : L"0");
			Write(a_file, L"General", L"bNumberEdge", a_g.numberEdge ? L"1" : L"0");
			Write(a_file, L"General", L"iNumberShows", std::to_wstring(a_g.numberShows));
			Write(a_file, L"General", L"iNumberFont", std::to_wstring(a_g.numberFont));
			Write(a_file, L"General", L"iNumberCase", std::to_wstring(a_g.numberCase));
			Write(a_file, L"General", L"bMeterDrains", a_g.meterDrains ? L"1" : L"0");
			Write(a_file, L"General", L"bFadeWhenStill", a_g.fadeWhenStill ? L"1" : L"0");
			Write(a_file, L"General", L"fFadeAfter", Number(a_g.fadeAfter));
			Write(a_file, L"General", L"bKeepBadShown", a_g.keepBad ? L"1" : L"0");
			Write(a_file, L"General", L"bFlashWorse", a_g.flashWorse ? L"1" : L"0");
			Write(a_file, L"General", L"iHotkey", std::to_wstring(a_g.hotkey));
			Write(a_file, L"General", L"iHotkeyMode", std::to_wstring(a_g.hotkeyMode));
			Write(a_file, L"General", L"fGroupSize", Number(a_g.groupSize));
			Write(a_file, L"General", L"fGroupMoveX", Number(a_g.groupX));
			Write(a_file, L"General", L"fGroupMoveY", Number(a_g.groupY));
			Write(a_file, L"General", L"iArrangement", std::to_wstring(static_cast<int>(a_g.arrangement)));
			Write(a_file, L"General", L"bFromFarEnd", a_g.fromFarEnd ? L"1" : L"0");
			Write(a_file, L"General", L"fLinePosX", Number(a_g.lineX));
			Write(a_file, L"General", L"fLinePosY", Number(a_g.lineY));
			Write(a_file, L"General", L"fSpacing", Number(a_g.spacing));
			Write(a_file, L"General", L"bCloseGaps", a_g.closeGaps ? L"1" : L"0");
			Write(a_file, L"General", L"iPerLine", std::to_wstring(a_g.perLine));
			Write(a_file, L"General", L"bWrapBefore", a_g.wrapBefore ? L"1" : L"0");
			Write(a_file, L"General", L"fLineGap", Number(a_g.lineGap));
			Write(a_file, L"General", L"sOrder", OrderText(a_g.order));
			Write(a_file, L"General", L"bWorstFirst", a_g.worstFirst ? L"1" : L"0");
			Write(a_file, L"General", L"iMaxShown", std::to_wstring(a_g.maxShown));
			Write(a_file, L"General", L"fGrowBad", Number(a_g.growBad));
			Write(a_file, L"General", L"bHideInCombat", a_g.hideInCombat ? L"1" : L"0");
			Write(a_file, L"General", L"bHideWeaponDrawn", a_g.hideWeaponDrawn ? L"1" : L"0");
			Write(a_file, L"General", L"bHideMounted", a_g.hideMounted ? L"1" : L"0");
			Write(a_file, L"General", L"bShowInMenus", a_g.showInMenus ? L"1" : L"0");
			Write(a_file, L"General", L"bFlashBetter", a_g.flashBetter ? L"1" : L"0");
			Write(a_file, L"General", L"bStageCallout", a_g.callout ? L"1" : L"0");
			Write(a_file, L"General", L"iSoundFrom", std::to_wstring(a_g.soundFrom));
			Write(a_file, L"General", L"iSound", std::to_wstring(a_g.sound));
			Write(a_file, L"General", L"bStagePips", a_g.stagePips ? L"1" : L"0");
			Write(a_file, L"General", L"bDiseasesInOrderCaught", a_g.diseaseOrderCaught ? L"1" : L"0");
			Write(a_file, L"General", L"bTrendArrow", a_g.trend ? L"1" : L"0");
			Write(a_file, L"General", L"bLine2WithFirst", a_g.line2WithFirst ? L"1" : L"0");
			// While it sits on the first, where that is: a mod that reads the place finds the row there.
			const auto [x2, y2] = a_g.line2WithFirst ? NextToFirst(a_g) : std::pair{ a_g.line2X, a_g.line2Y };
			Write(a_file, L"General", L"fLine2PosX", Number(x2));
			Write(a_file, L"General", L"iLine2FromFarEnd", std::to_wstring(a_g.line2FromFarEnd));
			Write(a_file, L"General", L"fLine2PosY", Number(y2));
			for (std::size_t k = 0; k < a_g.customColors.size(); ++k) {
				Write(a_file, L"General", std::format(L"sStage{}Color", k).c_str(), Hex(a_g.customColors[k]));
			}
		}

		void WriteIcon(const std::wstring& a_file, Needs::Id a_id, const Icon& a_i)
		{
			const auto section = Wide(Needs::Name(a_id));
			Write(a_file, section, L"fPosX", Number(a_i.x));
			Write(a_file, section, L"fPosY", Number(a_i.y));
			Write(a_file, section, L"fSize", Number(a_i.size));
			Write(a_file, section, L"fOpacity", Number(a_i.opacity));
			Write(a_file, section, L"bEnabled", a_i.enabled ? L"1" : L"0");
			Write(a_file, section, L"bShowNumber", a_i.showNumber ? L"1" : L"0");
			Write(a_file, section, L"bHideWhenFine", a_i.hideWhenFine ? L"1" : L"0");
			Write(a_file, section, L"bHideFromStage", a_i.hideFromStage ? L"1" : L"0");
			Write(a_file, section, L"fNumberX", Number(a_i.numberX));
			Write(a_file, section, L"fNumberY", Number(a_i.numberY));
			if (!a_i.source.empty()) {
				Write(a_file, section, L"sSource", Wide(a_i.source));
			}
			Write(a_file, section, L"iFineUpTo", std::to_wstring(a_i.fineUpTo));
			Write(a_file, section, L"sArt", a_i.art.empty() ? std::wstring(L"-") : Wide(a_i.art));
			Write(a_file, section, L"iWhere", std::to_wstring(a_i.where));
			Write(a_file, section, L"iGroup", std::to_wstring(a_i.group));
			Write(a_file, section, L"iColors", std::to_wstring(a_i.colors));
			for (std::size_t k = 0; k < a_i.ownColors.size(); ++k) {
				Write(a_file, section, std::format(L"sStage{}Color", k).c_str(), Hex(a_i.ownColors[k]));
			}
			Write(a_file, section, L"bFadeStill", a_i.fadeStill ? L"1" : L"0");
			Write(a_file, section, L"fFadeTo", Number(a_i.fadeTo));
			Write(a_file, section, L"fFadeAfter", Number(a_i.fadeAfter));
			Write(a_file, section, L"bPictureEachStage", a_i.pictureEachStage ? L"1" : L"0");
			for (std::size_t k = 0; k < a_i.stageArt.size(); ++k) {
				Write(a_file, section, std::format(L"sStage{}Picture", k).c_str(), a_i.stageArt[k].empty() ? std::wstring(L"-") : Wide(a_i.stageArt[k]));
			}
		}

		std::string Utf8(const std::wstring& a_text)
		{
			if (a_text.empty()) {
				return {};
			}
			const int   n = WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), nullptr, 0, nullptr, nullptr);
			std::string out(static_cast<std::size_t>(n), '\0');
			WideCharToMultiByte(CP_UTF8, 0, a_text.c_str(), static_cast<int>(a_text.size()), out.data(), n, nullptr, nullptr);
			return out;
		}

		// A preset is a look and a layout: it never switches the widget on or off, and whether
		// one is in use doesn't depend on the switch.
		// Nor which icons exist (one per disease, 3.0).
		General WithSwitch(General a_general, const General& a_keep)
		{
			a_general.showWidget = a_keep.showWidget;
			a_general.diseaseEach = a_keep.diseaseEach;
			a_general.diseaseArt = a_keep.diseaseArt;
			a_general.styleOffered = a_keep.styleOffered;
			// Nor the pinned row (4.0): a preset can place and style it, not turn it on or off.
			a_general.pinned.show = a_keep.pinned.show;
			return a_general;
		}

		// The same, for a preset or the defaults with nothing to say about the pinned row: the
		// player's stays exactly as it is (4.0, unlike every other key a preset leaves out).
		General WithPinned(General a_general, const General& a_keep, bool a_has)
		{
			a_general = WithSwitch(std::move(a_general), a_keep);
			if (!a_has) {
				a_general.pinned = a_keep.pinned;
			}
			return a_general;
		}

		// Call with the lock held.
		void ScanPresetsLocked()
		{
			presets.clear();
			std::error_code ec;
			for (const auto& entry : std::filesystem::directory_iterator(PresetDir(), ec)) {
				if (!entry.is_regular_file() || _wcsicmp(entry.path().extension().c_str(), L".ini") != 0) {
					continue;
				}
				const auto file = entry.path().wstring();
				Preset     p;
				p.file = entry.path();
				const auto name = ReadString(file, L"Preset", L"sName");
				p.name = Utf8(name.empty() ? entry.path().stem().wstring() : name);
				p.note = Utf8(ReadString(file, L"Preset", L"sNote"));
				p.general = ReadGeneral(file, defaultGeneral);
				p.hasPinned = HasPinned(file);
				for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
					p.icons[id] = ReadIcon(file, static_cast<Needs::Id>(id), defaults[id]);
				}
				presets.push_back(std::move(p));
			}
			std::ranges::sort(presets, [](const Preset& a, const Preset& b) { return _stricmp(a.name.c_str(), b.name.c_str()) < 0; });
			logs::info("{} preset(s) in {}", presets.size(), PresetDir().string());
		}
	}

	void Load()
	{
		std::scoped_lock l(lock);
		const auto defaultsFile = DefaultsPath();
		const auto customFile = CustomPath();
		for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
			const auto need = static_cast<Needs::Id>(id);
			Icon       fallback;
			fallback.x = DefaultX(id);
			fallback.y = DefaultY(id);
			// An extra icon's own file can set where it starts; NeedsWidget.ini still wins.
			if (const auto* extra = Extras::Get(need)) {
				fallback = ReadIcon(extra->file.wstring(), L"Icon", fallback);
			}
			defaults[id] = ReadIcon(defaultsFile, need, fallback);
			current[id] = ReadIcon(customFile, need, defaults[id]);
			if (!Needs::Used(need)) {
				continue;
			}
			const auto& i = current[id];
			logs::info("{}: x {:.1f} y {:.1f} size {:.0f} opacity {:.0f} shown {} number {} hide-when-fine {}",
				Needs::Name(need), i.x, i.y, i.size, i.opacity, i.enabled, i.showNumber, i.hideWhenFine);
		}
		defaultGeneral = ReadGeneral(defaultsFile, General{});
		currentGeneral = ReadGeneral(customFile, defaultGeneral);
		// Tom, 2026-12-26: on for new players, off for anyone who has already set the mod up. Their
		// saved file has no [Pinned]; one written since 4.0 always has (SaveLocked).
		std::error_code missing;
		if (!HasPinned(customFile) && std::filesystem::exists(customFile, missing)) {
			currentGeneral.pinned.show = false;
			logs::info("pinned items: off, the saved settings are from before 4.0");
		}
		style = ReadStyle(defaultsFile);
		// The middle of the built-in needs' default layout, so an addon doesn't move
		// where everyone's group scales about.
		anchorX = anchorY = 0.0f;
		for (std::uint32_t id = 0; id < Needs::kBuiltInCount; ++id) {
			anchorX += defaults[id].x / static_cast<float>(Needs::kBuiltInCount);
			anchorY += defaults[id].y / static_cast<float>(Needs::kBuiltInCount);
		}
		saved = current;
		savedGeneral = currentGeneral;
		dirty = true;
		ScanPresetsLocked();
		logs::info("look {} (0 ring, 1 bar, 2 icon only, 3 fill), style {} ({}), colour icons {}, colours {} (0 bone to red, 1 green to red, 2 custom, 3 the style's), pulse {}",
			static_cast<int>(currentGeneral.look), currentGeneral.style.empty() ? "none" : currentGeneral.style,
			currentGeneral.style.empty() ? "the look" : Styles::Find(currentGeneral.style) ? "found" : "NOT FOUND, using the look",
			currentGeneral.tintArt, static_cast<int>(currentGeneral.colors), currentGeneral.pulseWorst);
		if (currentGeneral.colors == ColorScheme::kCustom) {
			const auto& c = currentGeneral.customColors;
			logs::info("custom colours {:06X} {:06X} {:06X} {:06X} {:06X} {:06X}", c[0], c[1], c[2], c[3], c[4], c[5]);
		}
		{
			const auto& p = currentGeneral.pinned;
			logs::info("pinned items: {}, at {:.1f}, {:.1f}, size {:.0f}, low up to {}, medium up to {}", p.show ? "on" : "off", p.x, p.y, p.size, p.low, p.medium);
		}
		logs::info("all icons: size {:.0f}, moved {:.1f}, {:.1f}, scaled about {:.1f}, {:.1f}",
			currentGeneral.groupSize, currentGeneral.groupX, currentGeneral.groupY, anchorX, anchorY);
		logs::info("arrangement {} (0 row, 1 column, 2 free), from the far end {}, at {:.1f}, {:.1f}, spacing {:.0f}%, close gaps {}, order {}",
			static_cast<int>(currentGeneral.arrangement), currentGeneral.fromFarEnd, currentGeneral.lineX, currentGeneral.lineY,
			currentGeneral.spacing, currentGeneral.closeGaps, std::filesystem::path(OrderText(currentGeneral.order)).string());
		logs::info("per row or column {} (0 no limit), new ones before {}, gap {:.0f}%",
			currentGeneral.perLine, currentGeneral.wrapBefore, currentGeneral.lineGap);
		logs::info("second row or column: {}, at {:.1f}, {:.1f}, from {} (-1 automatic, 0 left or top, 1 right or bottom, 2 the middle)",
			currentGeneral.line2WithFirst ? "with the first" : "a place of its own", currentGeneral.line2X, currentGeneral.line2Y, currentGeneral.line2FromFarEnd);
	}

	static bool SaveLocked()
	{
		const auto file = CustomPath();
		writeFailures = 0;
		pending.emplace(PendingFile{ file, {} });  // a whole new file, so only what differs is in it
		int sections = 0;
		if (!(currentGeneral == defaultGeneral)) {
			WriteGeneral(file, currentGeneral);
			++sections;
		}
		for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
			if (current[id] == defaults[id] || !Needs::Used(static_cast<Needs::Id>(id))) {
				continue;
			}
			WriteIcon(file, static_cast<Needs::Id>(id), current[id]);
			++sections;
		}
		if (sections > 0 && currentGeneral == defaultGeneral) {
			WritePinned(file, currentGeneral.pinned);  // or next time this file would look older than 4.0
		}
		bool written = true;
		if (sections > 0) {
			written = WritePending();
		} else {
			std::error_code ec;
			std::filesystem::remove(file, ec);  // all defaults: no file at all
			if (ec) {
				logs::warn("could not clear {}: {}", std::filesystem::path(file).string(), ec.message());
				written = false;
			}
		}
		pending.reset();
		if (!written) {
			logs::warn("settings NOT saved to {}", std::filesystem::path(file).string());
			return false;
		}
		saved = current;
		savedGeneral = currentGeneral;
		logs::info("settings saved to {}: {} section(s) differ from the defaults", std::filesystem::path(file).string(), sections);
		return true;
	}

	bool Save()
	{
		std::scoped_lock l(lock);
		return SaveLocked();
	}

	// ladydias, 2026-10-28: hid the instrument icons and they came back next time. Hiding
	// only lasted until the game closed unless Save settings was pressed as well, so Show
	// this icon now keeps itself. Writes what was saved plus this one change, so a preset
	// being tried or a half-moved slider still waits for Save settings.
	bool SaveShown(Needs::Id a_id)
	{
		std::scoped_lock l(lock);
		if (a_id >= Needs::kCount) {
			return false;
		}
		const auto liveIcons = current;
		const auto liveGeneral = currentGeneral;
		const bool shown = current[a_id].enabled;
		current = saved;
		currentGeneral = savedGeneral;
		current[a_id].enabled = shown;
		const bool written = SaveLocked();
		current = liveIcons;
		currentGeneral = liveGeneral;
		return written;
	}

	bool SaveShowWidget(bool a_show)
	{
		std::scoped_lock l(lock);
		currentGeneral.showWidget = a_show;
		const auto liveIcons = current;
		const auto liveGeneral = currentGeneral;
		current = saved;
		currentGeneral = savedGeneral;
		currentGeneral.showWidget = a_show;
		const bool written = SaveLocked();
		current = liveIcons;
		currentGeneral = liveGeneral;
		logs::info("widget switched {}{}", a_show ? "on" : "off", written ? "" : " (could not save it)");
		return written;
	}

	bool SavePinnedShow(bool a_show)
	{
		std::scoped_lock l(lock);
		currentGeneral.pinned.show = a_show;
		const auto liveIcons = current;
		const auto liveGeneral = currentGeneral;
		current = saved;
		currentGeneral = savedGeneral;
		currentGeneral.pinned.show = a_show;
		const bool written = SaveLocked();
		current = liveIcons;
		currentGeneral = liveGeneral;
		dirty = true;
		logs::info("pinned items switched {}{}", a_show ? "on" : "off", written ? "" : " (could not save it)");
		return written;
	}

	bool SaveStyleOffered()
	{
		std::scoped_lock l(lock);
		currentGeneral.styleOffered = true;
		const auto liveIcons = current;
		const auto liveGeneral = currentGeneral;
		current = saved;
		currentGeneral = savedGeneral;
		currentGeneral.styleOffered = true;
		const bool written = SaveLocked();
		current = liveIcons;
		currentGeneral = liveGeneral;
		return written;
	}

	bool SaveDiseaseArt(const std::vector<std::string>& a_keys, const std::string& a_art)
	{
		std::scoped_lock l(lock);
		const auto set = [&](General& a_g) {
			for (const auto& key : a_keys) {
				if (a_art.empty()) {
					a_g.diseaseArt.erase(key);
				} else {
					a_g.diseaseArt[key] = a_art;
				}
			}
		};
		set(currentGeneral);
		const auto liveIcons = current;
		const auto liveGeneral = currentGeneral;
		current = saved;
		currentGeneral = savedGeneral;
		set(currentGeneral);
		const bool written = SaveLocked();
		current = liveIcons;
		currentGeneral = liveGeneral;
		dirty = true;
		logs::info("disease picture {} for {} ({} spell(s)){}", a_art.empty() ? "back to its own" : a_art,
			a_keys.empty() ? "nothing" : a_keys.front(), a_keys.size(), written ? "" : " (could not save it)");
		return written;
	}

	void ScanPresets()
	{
		std::scoped_lock l(lock);
		ScanPresetsLocked();
	}

	std::vector<Preset> GetPresets()
	{
		std::scoped_lock l(lock);
		return presets;
	}

	void ApplyPreset(const Preset& a_preset)
	{
		std::scoped_lock l(lock);
		currentGeneral = WithPinned(a_preset.general, currentGeneral, a_preset.hasPinned);
		current = a_preset.icons;
		dirty = true;
		logs::info("preset applied: {}", a_preset.name);
	}

	bool IsInUse(const Preset& a_preset)
	{
		std::scoped_lock l(lock);
		return currentGeneral == WithPinned(a_preset.general, currentGeneral, a_preset.hasPinned) && current == a_preset.icons;
	}

	bool MatchesDefaults()
	{
		std::scoped_lock l(lock);
		return currentGeneral == WithPinned(defaultGeneral, currentGeneral, false) && current == defaults;
	}

	std::filesystem::path ExportPreset()
	{
		std::scoped_lock l(lock);
		std::error_code  ec;
		std::filesystem::create_directories(PresetDir(), ec);
		std::filesystem::path path;
		for (int n = 1; n < 1000; ++n) {
			const auto candidate = PresetDir() / (n == 1 ? std::wstring(L"My settings.ini") : std::format(L"My settings {}.ini", n));
			if (!std::filesystem::exists(candidate, ec)) {
				path = candidate;
				break;
			}
		}
		if (path.empty()) {
			logs::warn("could not find a free preset file name in {}", PresetDir().string());
			return {};
		}
		const auto file = path.wstring();
		writeFailures = 0;
		// Built in memory and written once, like Save (Tom, TEST33: a huge FPS drop on Copy and Paste,
		// from hundreds of WritePrivateProfileString calls).
		pending.emplace(PendingFile{ file, {} });
		Write(file, L"Preset", L"sName", path.stem().wstring());
		Write(file, L"Preset", L"sNote", L"Saved from the menu. Add who made it and which UI it is for.");
		// Everything, not only what differs: a preset has to look the same whatever
		// defaults the next person has.
		WriteGeneral(file, currentGeneral);
		for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
			if (Needs::Used(static_cast<Needs::Id>(id))) {
				WriteIcon(file, static_cast<Needs::Id>(id), current[id]);
			}
		}
		const bool written = WritePending();
		pending.reset();
		if (!written || !std::filesystem::exists(path, ec)) {
			logs::warn("could not write {}", path.string());
			return {};
		}
		ScanPresetsLocked();
		logs::info("settings exported as a preset: {}", path.string());
		return path;
	}

	// 3.0 (Fable, Tom): a preset as text for the clipboard, so players share one in a comment.
	std::string PresetText()
	{
		std::scoped_lock l(lock);
		// Built in memory only: no file (Tom, TEST33: the FPS drop).
		const std::wstring file = L"<clipboard>";
		pending.emplace(PendingFile{ file, {} });
		Write(file, L"Preset", L"sName", L"Pasted preset");
		Write(file, L"Preset", L"sNote", L"Pasted from someone's copy. Add who made it and which UI it is for.");
		WriteGeneral(file, currentGeneral);
		for (std::uint32_t id = 0; id < Needs::kCount; ++id) {
			if (Needs::Used(static_cast<Needs::Id>(id))) {
				WriteIcon(file, static_cast<Needs::Id>(id), current[id]);
			}
		}
		std::wstring text;
		for (const auto& [section, keys] : pending->sections) {
			text += std::format(L"[{}]\r\n", section);
			for (const auto& [key, value] : keys) {
				text += std::format(L"{}={}\r\n", key, value);
			}
			text += L"\r\n";
		}
		pending.reset();
		if (text.empty()) {
			return {};
		}
		// UTF-8 for the clipboard; Paste writes it back as it came.
		const int   n = WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
		std::string out(static_cast<std::size_t>(n), '\0');
		WideCharToMultiByte(CP_UTF8, 0, text.c_str(), static_cast<int>(text.size()), out.data(), n, nullptr, nullptr);
		return out;
	}

	std::filesystem::path PastePreset(const std::string& a_text)
	{
		if (a_text.find("[General]") == std::string::npos) {
			logs::info("paste preset: the clipboard holds no [General] section, so it isn't a preset");
			return {};
		}
		std::filesystem::path path;
		{
			std::scoped_lock l(lock);
			std::error_code  ec;
			std::filesystem::create_directories(PresetDir(), ec);
			for (int n = 1; n < 1000; ++n) {
				const auto candidate = PresetDir() / (n == 1 ? std::wstring(L"Pasted preset.ini") : std::format(L"Pasted preset {}.ini", n));
				if (!std::filesystem::exists(candidate, ec)) {
					path = candidate;
					break;
				}
			}
			if (path.empty()) {
				return {};
			}
			std::ofstream out(path, std::ios::binary);
			out << a_text;
			if (!out) {
				logs::warn("paste preset: could not write {}", path.string());
				return {};
			}
		}
		ScanPresets();
		for (const auto& preset : GetPresets()) {
			if (preset.file == path) {
				ApplyPreset(preset);
				logs::info("pasted a preset as {} and applied it", path.string());
				return path;
			}
		}
		return {};
	}

	void ShowAllNumbers(bool a_show)
	{
		std::scoped_lock l(lock);
		for (auto& i : current) {
			i.showNumber = a_show;
		}
		dirty = true;
	}

	void RestoreAllDefaults()
	{
		std::scoped_lock l(lock);
		currentGeneral = WithPinned(defaultGeneral, currentGeneral, false);  // the Default preset
		current = defaults;
		dirty = true;
	}

	void RestoreDefaults(Needs::Id a_id)
	{
		std::scoped_lock l(lock);
		if (a_id < Needs::kCount) {
			current[a_id] = defaults[a_id];
			dirty = true;
		}
	}

	void RestoreGeneralDefaults()
	{
		std::scoped_lock l(lock);
		auto keep = std::move(currentGeneral.diseaseArt);  // not on the General page
		const auto pinned = currentGeneral.pinned;  // has its own page and its own button
		currentGeneral = defaultGeneral;
		currentGeneral.diseaseArt = std::move(keep);
		currentGeneral.pinned = pinned;
		dirty = true;
	}

	void RestorePinnedDefaults()
	{
		std::scoped_lock l(lock);
		const bool show = currentGeneral.pinned.show;
		currentGeneral.pinned = defaultGeneral.pinned;
		currentGeneral.pinned.show = show;
		dirty = true;
	}

	std::array<PinnedItem, PinnedItems::kKinds> Pinned::DefaultItems()
	{
		std::array<PinnedItem, PinnedItems::kKinds> items{};
		for (std::uint32_t k = 0; k < PinnedItems::kKinds; ++k) {
			const auto& info = PinnedItems::Info(k);
			items[k].show = info.show;
			items[k].color = info.color;
			if (info.low > 0) {
				items[k].ownLevels = true;
				items[k].low = info.low;
				items[k].medium = info.medium;
			}
		}
		return items;
	}

	std::array<int, PinnedItems::kKinds> Pinned::DefaultPlaces()
	{
		std::array<int, PinnedItems::kKinds> order{};
		for (int k = 0; k < static_cast<int>(PinnedItems::kKinds); ++k) {
			order[k] = k;
		}
		return order;
	}

	Stock Pinned::StockOf(std::uint32_t a_kind, int a_count) const
	{
		const auto& item = items[a_kind];
		const int   lowTo = item.ownLevels ? item.low : low;
		const int   mediumTo = item.ownLevels ? item.medium : medium;
		return a_count <= 0 ? Stock::kNone : a_count <= lowTo ? Stock::kLow : a_count <= mediumTo ? Stock::kMedium : Stock::kHigh;
	}

	Icon Get(Needs::Id a_id)
	{
		std::scoped_lock l(lock);
		return a_id < Needs::kCount ? current[a_id] : Icon{};
	}

	void Set(Needs::Id a_id, const Icon& a_icon)
	{
		std::scoped_lock l(lock);
		if (a_id < Needs::kCount && !(current[a_id] == a_icon)) {
			current[a_id] = a_icon;
			dirty = true;
		}
	}

	General GetGeneral()
	{
		std::scoped_lock l(lock);
		return currentGeneral;
	}

	General GetGeneralDefaults()
	{
		std::scoped_lock l(lock);
		return defaultGeneral;
	}

	Icon GetDefaults(Needs::Id a_id)
	{
		std::scoped_lock l(lock);
		return a_id < Needs::kCount ? defaults[a_id] : Icon{};
	}

	void SetGeneral(const General& a_general)
	{
		std::scoped_lock l(lock);
		if (!(currentGeneral == a_general)) {
			currentGeneral = a_general;
			dirty = true;
		}
	}

	Style GetStyle()
	{
		std::scoped_lock l(lock);
		return style;
	}

	std::array<std::uint32_t, 6> StageColors(ColorScheme a_scheme)
	{
		switch (a_scheme) {
		case ColorScheme::kGreenToRed:
			return GREEN_TO_RED;
		case ColorScheme::kBlueToOrange:
			return BLUE_TO_ORANGE;
		case ColorScheme::kCustom:
			{
				std::scoped_lock l(lock);
				return currentGeneral.customColors;
			}
		default:
			return BONE_TO_RED;
		}
	}

	std::array<std::uint32_t, 6> StageColors(const General& a_general)
	{
		if (a_general.colors == ColorScheme::kCustom) {
			return a_general.customColors;
		}
		// A dark-ink style (Parchment, Septim) always uses its own: bright colours would vanish on it.
		if (const auto picked = Styles::Find(a_general.style); picked && (picked->ownColors || a_general.colors == ColorScheme::kStyle)) {
			return picked->colors;
		}
		return StageColors(a_general.colors == ColorScheme::kStyle ? ColorScheme::kBoneToRed : a_general.colors);
	}

	std::pair<float, float> NextToFirst(const General& a_general)
	{
		// One step of usual icons (64 units at 75%) on a 1280 x 720 movie.
		const float step = 48.0f * a_general.groupSize / 100.0f * (1.0f + a_general.lineGap / 100.0f);
		if (a_general.arrangement == Arrangement::kColumn) {
			const float x = step / 12.8f;
			return { std::clamp(a_general.lineX + (a_general.lineX > 50.0f ? -x : x), 0.0f, 100.0f), a_general.lineY };
		}
		const float y = step / 7.2f;
		return { a_general.lineX, std::clamp(a_general.lineY + (a_general.lineY > y ? -y : y), 0.0f, 100.0f) };
	}

	bool Line2FromFarEnd(const General& a_general)
	{
		if (a_general.line2WithFirst || a_general.line2FromFarEnd >= 0) {
			return a_general.line2FromFarEnd == 1;
		}
		// Automatic: the first row's end, as up to 3.0 (a second row set up then doesn't move), unless
		// that runs it straight off the edge it starts by: with the defaults, the first row's right end
		// growing left and the second row at x 4 grew left off the screen. Then it grows inwards.
		const float at = a_general.arrangement == Arrangement::kColumn ? a_general.line2Y : a_general.line2X;
		if (a_general.fromFarEnd && at < 15.0f) {
			return false;
		}
		if (!a_general.fromFarEnd && at > 85.0f) {
			return true;
		}
		return a_general.fromFarEnd;
	}

	std::optional<std::array<std::uint32_t, 6>> IconColors(const Icon& a_icon, const General& a_general)
	{
		if (a_icon.colors < 0) {
			return std::nullopt;
		}
		if (a_icon.colors == static_cast<int>(ColorScheme::kCustom)) {
			return a_icon.ownColors;
		}
		auto g = a_general;
		g.colors = static_cast<ColorScheme>(a_icon.colors);
		return StageColors(g);
	}

	bool HasUnsavedChanges()
	{
		std::scoped_lock l(lock);
		return !(current == saved) || !(currentGeneral == savedGeneral);
	}

	bool ConsumeDirty()
	{
		return dirty.exchange(false);
	}

	Placed Place(const Icon& a_icon, const General& a_general)
	{
		std::scoped_lock l(lock);
		const float k = a_general.groupSize / 100.0f;
		return { anchorX + (a_icon.x - anchorX) * k + a_general.groupX,
			anchorY + (a_icon.y - anchorY) * k + a_general.groupY,
			a_icon.size * k };
	}

	void MarkEditing()
	{
		lastEdit = NowMs();
	}

	bool IsEditing()
	{
		return NowMs() - lastEdit.load() < EDITING_FOR_MS;
	}
}
