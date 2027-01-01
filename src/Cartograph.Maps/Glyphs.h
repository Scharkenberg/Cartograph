// Shapes names with DirectWrite, in the phone's own fonts, and keeps each letter as a distance field in one texture:
// such letters stay sharp at every size and angle.
#pragma once
#include "Common.h"
#include "core/Labels.h"
#include <map>
#include <unordered_map>

namespace carto
{
	struct Glyphs final : Shaper
	{
		static constexpr int AtlasSize = carto::AtlasSize;

		Glyphs();
		Shape const& Get(std::string const& text, bool strong, bool wrap) override;

		// Starts again when the texture is nearly full. Only between two placements.
		void MakeRoom();

		std::vector<uint8_t> const& Pixels() const { return m_pixels; }
		// The rows that changed since the last call; top == bottom when none did.
		std::pair<int, int> TakeChanged();

	private:
		struct Renderer;
		struct Slot { float x{}, y{}, width{}, height{}, u0{}, v0{}, u1{}, v1{}; };
		Slot const& Letter(DWRITE_GLYPH_RUN const& run, uint16_t index);

		winrt::com_ptr<IDWriteFactory> m_factory;
		winrt::com_ptr<IDWriteTextFormat> m_formats[2];
		std::unordered_map<std::string, Shape> m_shapes;
		std::map<std::pair<IDWriteFontFace*, uint16_t>, Slot> m_letters;
		std::vector<winrt::com_ptr<IDWriteFontFace>> m_faces; // keeps the addresses above valid
		std::vector<uint8_t> m_pixels;
		int m_x{}, m_y{}, m_row{}, m_changedTop{ AtlasSize }, m_changedBottom{};
	};
}
