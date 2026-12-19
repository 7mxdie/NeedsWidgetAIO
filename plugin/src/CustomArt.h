#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

// 3.1 (OverMaid: "a folder for custom icons"). Players put their own pictures (PNG best; JPG, BMP,
// GIF, TIFF and whatever else Windows itself can open) in Data/Interface/NeedsWidget/custom/. At
// start-up, and from the menu's Look again, each one becomes icons/custom_<name>.swf: a 64 x 64
// picture movie like ours, the picture's longer side fitted to 52 and centred, so the Picture list
// shows it under "Custom". White pictures take the stage colours as ours do; coloured ones get
// multiplied by them (or switch off General > Colour the icons).
//
// No CommonLib in here, so it can be built and checked on its own (scratch test, Ruffle).
namespace CustomArt
{
	// Converts what is new or changed since its .swf was written. Returns how many it wrote.
	int Convert(const std::filesystem::path& a_from, const std::filesystem::path& a_to, const std::function<void(const std::string&)>& a_log);

	// The picture name a file becomes: "custom_" and the file name in lower case, a-z 0-9 and -.
	std::string NameFor(const std::filesystem::path& a_file);

	// A one-frame SWF 8 showing the picture: rows of premultiplied ARGB, top first.
	std::vector<std::uint8_t> MakeSwf(const std::vector<std::uint8_t>& a_argb, unsigned a_width, unsigned a_height);
}
