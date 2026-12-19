#include "CustomArt.h"

#include <Windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cwctype>
#include <string_view>
#include <format>
#include <fstream>
#include <system_error>

namespace CustomArt
{
	namespace
	{
		using Microsoft::WRL::ComPtr;

		constexpr unsigned CANVAS = 64;   // the widget's picture canvas, in units
		constexpr unsigned TWIPS = 20;
		constexpr float    FIT = 52.0f;   // the longer side, as import_icons.py fits our own glyphs
		constexpr unsigned MAX_PIXELS = 128;  // bigger pictures are scaled down first: the icon is small on screen

		struct Bits
		{
			std::vector<std::uint8_t> out;
			int                       used{ 8 };

			void U(std::uint32_t a_value, int a_n)
			{
				for (int k = a_n - 1; k >= 0; --k) {
					if (used == 8) {
						out.push_back(0);
						used = 0;
					}
					if ((a_value >> k) & 1) {
						out.back() |= static_cast<std::uint8_t>(0x80 >> used);
					}
					++used;
				}
			}
			void S(std::int32_t a_value, int a_n) { U(static_cast<std::uint32_t>(a_value) & ((a_n >= 32) ? 0xFFFFFFFFu : ((1u << a_n) - 1)), a_n); }
		};

		int SBits(std::initializer_list<std::int32_t> a_values)
		{
			int n = 1;
			for (const auto v : a_values) {
				const std::uint32_t m = static_cast<std::uint32_t>(v >= 0 ? v : ~v);
				int                 bits = 0;
				while ((m >> bits) != 0) {
					++bits;
				}
				n = (std::max)(n, bits + 1);
			}
			return n;
		}

		void Put16(std::vector<std::uint8_t>& a_out, std::uint32_t a_v)
		{
			a_out.push_back(static_cast<std::uint8_t>(a_v & 0xFF));
			a_out.push_back(static_cast<std::uint8_t>((a_v >> 8) & 0xFF));
		}

		void Put32(std::vector<std::uint8_t>& a_out, std::uint32_t a_v)
		{
			Put16(a_out, a_v & 0xFFFF);
			Put16(a_out, a_v >> 16);
		}

		void Append(std::vector<std::uint8_t>& a_out, const std::vector<std::uint8_t>& a_more)
		{
			a_out.insert(a_out.end(), a_more.begin(), a_more.end());
		}

		std::vector<std::uint8_t> Rect(std::int32_t a_x0, std::int32_t a_x1, std::int32_t a_y0, std::int32_t a_y1)
		{
			Bits      b;
			const int n = SBits({ a_x0, a_x1, a_y0, a_y1 });
			b.U(static_cast<std::uint32_t>(n), 5);
			for (const auto v : { a_x0, a_x1, a_y0, a_y1 }) {
				b.S(v, n);
			}
			return b.out;
		}

		std::vector<std::uint8_t> Tag(std::uint32_t a_code, const std::vector<std::uint8_t>& a_body)
		{
			std::vector<std::uint8_t> out;
			if (a_body.size() < 0x3F) {
				Put16(out, (a_code << 6) | static_cast<std::uint32_t>(a_body.size()));
			} else {
				Put16(out, (a_code << 6) | 0x3F);
				Put32(out, static_cast<std::uint32_t>(a_body.size()));
			}
			Append(out, a_body);
			return out;
		}

		// A zlib stream of stored (uncompressed) deflate blocks: valid zlib, no compressor needed.
		// The pictures are at most 128 x 128, so 64 KB at worst.
		std::vector<std::uint8_t> ZlibStored(const std::vector<std::uint8_t>& a_data)
		{
			std::vector<std::uint8_t> out{ 0x78, 0x01 };
			std::size_t               at = 0;
			do {
				const std::size_t n = (std::min)(a_data.size() - at, std::size_t{ 65535 });
				out.push_back(at + n == a_data.size() ? 1 : 0);
				Put16(out, static_cast<std::uint32_t>(n));
				Put16(out, static_cast<std::uint32_t>(~n & 0xFFFF));
				out.insert(out.end(), a_data.begin() + static_cast<std::ptrdiff_t>(at), a_data.begin() + static_cast<std::ptrdiff_t>(at + n));
				at += n;
			} while (at < a_data.size());
			std::uint32_t a = 1, b = 0;
			for (const auto byte : a_data) {
				a = (a + byte) % 65521;
				b = (b + a) % 65521;
			}
			const std::uint32_t adler = (b << 16) | a;
			for (int k = 3; k >= 0; --k) {
				out.push_back(static_cast<std::uint8_t>((adler >> (k * 8)) & 0xFF));
			}
			return out;
		}

		// The file's pixels, scaled down to at most MAX_PIXELS a side, as premultiplied ARGB.
		bool Decode(IWICImagingFactory* a_factory, const std::filesystem::path& a_file, std::vector<std::uint8_t>& a_argb, unsigned& a_w, unsigned& a_h, std::string& a_why)
		{
			ComPtr<IWICBitmapDecoder> decoder;
			HRESULT                   hr = a_factory->CreateDecoderFromFilename(a_file.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder);
			if (FAILED(hr)) {
				a_why = std::format("Windows can't open it as a picture ({:08X})", static_cast<std::uint32_t>(hr));
				return false;
			}
			ComPtr<IWICBitmapFrameDecode> frame;
			UINT                          w = 0, h = 0;
			if (FAILED(decoder->GetFrame(0, &frame)) || FAILED(frame->GetSize(&w, &h)) || w == 0 || h == 0) {
				a_why = "it has no picture in it";
				return false;
			}
			ComPtr<IWICBitmapSource> source = frame;
			if ((std::max)(w, h) > MAX_PIXELS) {
				const float k = static_cast<float>(MAX_PIXELS) / static_cast<float>((std::max)(w, h));
				const UINT  nw = (std::max)(1u, static_cast<UINT>(std::lround(w * k)));
				const UINT  nh = (std::max)(1u, static_cast<UINT>(std::lround(h * k)));
				ComPtr<IWICBitmapScaler> scaler;
				if (FAILED(a_factory->CreateBitmapScaler(&scaler)) || FAILED(scaler->Initialize(frame.Get(), nw, nh, WICBitmapInterpolationModeFant))) {
					a_why = "it couldn't be scaled down";
					return false;
				}
				source = scaler;
				w = nw;
				h = nh;
			}
			ComPtr<IWICFormatConverter> converter;
			if (FAILED(a_factory->CreateFormatConverter(&converter)) ||
				FAILED(converter->Initialize(source.Get(), GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeCustom))) {
				a_why = "its colours couldn't be read";
				return false;
			}
			std::vector<std::uint8_t> bgra(static_cast<std::size_t>(w) * h * 4);
			if (FAILED(converter->CopyPixels(nullptr, w * 4, static_cast<UINT>(bgra.size()), bgra.data()))) {
				a_why = "its pixels couldn't be read";
				return false;
			}
			a_argb.resize(bgra.size());
			for (std::size_t p = 0; p < bgra.size(); p += 4) {
				a_argb[p] = bgra[p + 3];
				a_argb[p + 1] = bgra[p + 2];
				a_argb[p + 2] = bgra[p + 1];
				a_argb[p + 3] = bgra[p];
			}
			a_w = w;
			a_h = h;
			return true;
		}
	}

	std::string NameFor(const std::filesystem::path& a_file)
	{
		std::string out = "custom_";
		bool        dash = false;
		for (const auto c : a_file.stem().wstring()) {
			if ((c >= L'a' && c <= L'z') || (c >= L'0' && c <= L'9')) {
				out += static_cast<char>(c);
				dash = false;
			} else if (c >= L'A' && c <= L'Z') {
				out += static_cast<char>(c - L'A' + L'a');
				dash = false;
			} else if (!dash && out.size() > 7) {
				out += '-';
				dash = true;
			}
		}
		while (out.ends_with('-')) {
			out.pop_back();
		}
		return out.size() > 7 ? out : std::string();
	}

	std::vector<std::uint8_t> MakeSwf(const std::vector<std::uint8_t>& a_argb, unsigned a_width, unsigned a_height)
	{
		// Where it sits on the 64 x 64 canvas, in twips.
		const float   k = FIT / static_cast<float>((std::max)(a_width, a_height));
		const auto    dw = static_cast<std::int32_t>(std::lround(a_width * k * TWIPS));
		const auto    dh = static_cast<std::int32_t>(std::lround(a_height * k * TWIPS));
		const auto    x0 = static_cast<std::int32_t>(CANVAS * TWIPS - dw) / 2;
		const auto    y0 = static_cast<std::int32_t>(CANVAS * TWIPS - dh) / 2;

		std::vector<std::uint8_t> tags;
		{
			// DefineBitsLossless2: id 1, 32-bit premultiplied ARGB.
			std::vector<std::uint8_t> body;
			Put16(body, 1);
			body.push_back(5);
			Put16(body, a_width);
			Put16(body, a_height);
			Append(body, ZlibStored(a_argb));
			Append(tags, Tag(36, body));
		}
		{
			// DefineShape3: id 2, a rectangle filled with the bitmap (clipped, smoothed), mapped so
			// its pixels span the rectangle. Drawn clockwise with the fill on the right, as
			// build_icons.py draws ours.
			std::vector<std::uint8_t> body;
			Put16(body, 2);
			Append(body, Rect(x0, x0 + dw, y0, y0 + dh));
			body.push_back(1);     // one fill style
			body.push_back(0x41);  // clipped bitmap
			Put16(body, 1);
			{
				Bits       m;
				const auto sx = static_cast<std::int32_t>(std::lround(static_cast<double>(dw) / a_width * 65536.0));
				const auto sy = static_cast<std::int32_t>(std::lround(static_cast<double>(dh) / a_height * 65536.0));
				m.U(1, 1);  // HasScale
				const int ns = SBits({ sx, sy });
				m.U(static_cast<std::uint32_t>(ns), 5);
				m.S(sx, ns);
				m.S(sy, ns);
				m.U(0, 1);  // HasRotate
				const int nt = SBits({ x0, y0 });
				m.U(static_cast<std::uint32_t>(nt), 5);
				m.S(x0, nt);
				m.S(y0, nt);
				Append(body, m.out);
			}
			body.push_back(0);  // no line styles
			Bits s;
			s.U(1, 4);  // NumFillBits
			s.U(0, 4);  // NumLineBits
			// Style change: move to the top left, FillStyle1 = 1.
			s.U(0, 1);
			s.U(0, 1);
			s.U(0, 1);
			s.U(1, 1);
			s.U(0, 1);
			s.U(1, 1);
			const int nm = SBits({ x0, y0 });
			s.U(static_cast<std::uint32_t>(nm), 5);
			s.S(x0, nm);
			s.S(y0, nm);
			s.U(1, 1);
			// Four straight edges: right, down, left, up.
			const auto edge = [&](bool a_vertical, std::int32_t a_d) {
				const int n = (std::max)(2, SBits({ a_d }));
				s.U(1, 1);  // edge
				s.U(1, 1);  // straight
				s.U(static_cast<std::uint32_t>(n - 2), 4);
				s.U(0, 1);  // not a general line
				s.U(a_vertical ? 1 : 0, 1);
				s.S(a_d, n);
			};
			edge(false, dw);
			edge(true, dh);
			edge(false, -dw);
			edge(true, -dh);
			s.U(0, 6);  // end
			Append(body, s.out);
			Append(tags, Tag(32, body));
		}
		{
			std::vector<std::uint8_t> body{ 0x02 };  // PlaceObject2: character, depth 1, id 2
			Put16(body, 1);
			Put16(body, 2);
			Append(tags, Tag(26, body));
		}
		Append(tags, Tag(1, {}));  // ShowFrame
		Append(tags, Tag(0, {}));  // End

		std::vector<std::uint8_t> body = Rect(0, CANVAS * TWIPS, 0, CANVAS * TWIPS);
		Put16(body, 30 << 8);  // 30 fps
		Put16(body, 1);        // one frame
		{
			std::vector<std::uint8_t> attributes;
			Put32(attributes, 0);  // AS2, no network
			Append(body, Tag(69, attributes));
		}
		Append(body, tags);
		std::vector<std::uint8_t> swf{ 'F', 'W', 'S', 8 };
		Put32(swf, static_cast<std::uint32_t>(8 + body.size()));
		Append(swf, body);
		return swf;
	}

	int Convert(const std::filesystem::path& a_from, const std::filesystem::path& a_to, const std::function<void(const std::string&)>& a_log)
	{
		std::error_code ec;
		if (!std::filesystem::is_directory(a_from, ec)) {
			return 0;
		}
		const HRESULT init = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
		int           written = 0;
		{
			ComPtr<IWICImagingFactory> factory;
			if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)))) {
				a_log("custom pictures: Windows' picture reader isn't available");
			} else {
				std::filesystem::create_directories(a_to, ec);
				for (const auto& entry : std::filesystem::directory_iterator(a_from, ec)) {
					if (!entry.is_regular_file(ec)) {
						continue;
					}
					const auto file = entry.path();
					auto       ext = file.extension().wstring();
					std::ranges::transform(ext, ext.begin(), [](wchar_t a_c) { return static_cast<wchar_t>(std::towlower(a_c)); });
					constexpr std::array<std::wstring_view, 8> PICTURES{ L".png", L".jpg", L".jpeg", L".bmp", L".gif", L".tif", L".tiff", L".dds" };
					if (std::ranges::find(PICTURES, ext) == PICTURES.end()) {
						continue;  // a note, or anything else that isn't a picture
					}
					const auto shown = file.filename().string();
					const auto name = NameFor(file);
					if (name.empty()) {
						a_log(std::format("custom picture {}: skipped, its name has no letters or digits to use", shown));
						continue;
					}
					const auto out = a_to / (name + ".swf");
					if (std::filesystem::exists(out, ec) && std::filesystem::last_write_time(out, ec) >= std::filesystem::last_write_time(file, ec)) {
						continue;  // done before and not changed since
					}
					std::vector<std::uint8_t> argb;
					unsigned                  w = 0, h = 0;
					std::string               why;
					if (!Decode(factory.Get(), file, argb, w, h, why)) {
						a_log(std::format("custom picture {}: skipped, {}", shown, why));
						continue;
					}
					const auto    swf = MakeSwf(argb, w, h);
					std::ofstream o(out, std::ios::binary | std::ios::trunc);
					o.write(reinterpret_cast<const char*>(swf.data()), static_cast<std::streamsize>(swf.size()));
					o.close();
					if (!o) {
						a_log(std::format("custom picture {}: could not write {}", shown, out.string()));
						continue;
					}
					++written;
					a_log(std::format("custom picture {}: {} x {} -> icons/{}.swf", shown, w, h, name));
				}
			}
		}
		if (SUCCEEDED(init)) {
			CoUninitialize();
		}
		return written;
	}
}
