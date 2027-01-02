#include "Glyphs.h"
#include "Log.h"
#include <cmath>

namespace carto
{
	namespace
	{
		constexpr float Em = 32;      // size of the letters in the texture
		constexpr int Fine = 3;       // each is first drawn this much larger, for an exact outline; odd, so that one fine pixel is the middle
		constexpr int Padding = 6;    // room for the halo around them
		constexpr double Radius = 8;  // the distance that the field covers, in texture pixels

		// Squared distance to the nearest zero, along one row or column (Felzenszwalb and Huttenlocher).
		void Transform(double* f, int n, int stride, std::vector<double>& d, std::vector<double>& z, std::vector<int>& v)
		{
			int k = 0;
			v[0] = 0; z[0] = -1e20; z[1] = 1e20;
			for (int q = 0; q < n; ++q) d[q] = f[q * stride];
			for (int q = 1; q < n; ++q)
			{
				double s;
				do
				{
					int const r = v[k];
					s = (d[q] - d[r] + double(q) * q - double(r) * r) / (2.0 * (q - r));
				} while (s <= z[k] && --k > -1);
				++k;
				v[k] = q; z[k] = s; z[k + 1] = 1e20;
			}
			for (int q = 0, j = 0; q < n; ++q)
			{
				while (z[j + 1] < q) ++j;
				f[q * stride] = d[v[j]] + double(q - v[j]) * (q - v[j]);
			}
		}

		void Distances(std::vector<double>& grid, int w, int h)
		{
			int const n = std::max(w, h);
			std::vector<double> d(n), z(n + 1);
			std::vector<int> v(n);
			for (int x = 0; x < w; ++x) Transform(&grid[x], h, w, d, z, v);
			for (int y = 0; y < h; ++y) Transform(&grid[size_t(y) * w], w, 1, d, z, v);
		}
	}

	// Collects the letters that DirectWrite lays out, with fallback fonts and right-to-left text already settled.
	struct Glyphs::Renderer : winrt::implements<Renderer, IDWriteTextRenderer>
	{
		Glyphs& owner;
		Shape& shape;
		float middleX, middleY;

		Renderer(Glyphs& o, Shape& s, float x, float y) : owner(o), shape(s), middleX(x), middleY(y) {}

		HRESULT __stdcall IsPixelSnappingDisabled(void*, BOOL* v) noexcept override { *v = TRUE; return S_OK; }
		HRESULT __stdcall GetCurrentTransform(void*, DWRITE_MATRIX* m) noexcept override { *m = { 1, 0, 0, 1, 0, 0 }; return S_OK; }
		HRESULT __stdcall GetPixelsPerDip(void*, FLOAT* v) noexcept override { *v = 1; return S_OK; }
		HRESULT __stdcall DrawUnderline(void*, FLOAT, FLOAT, DWRITE_UNDERLINE const*, IUnknown*) noexcept override { return S_OK; }
		HRESULT __stdcall DrawStrikethrough(void*, FLOAT, FLOAT, DWRITE_STRIKETHROUGH const*, IUnknown*) noexcept override { return S_OK; }
		HRESULT __stdcall DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL, IUnknown*) noexcept override { return S_OK; }

		HRESULT __stdcall DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, DWRITE_GLYPH_RUN const* run, DWRITE_GLYPH_RUN_DESCRIPTION const*, IUnknown*) noexcept override
		try
		{
			bool const rightToLeft = run->bidiLevel & 1;
			for (uint32_t i = 0; i < run->glyphCount; ++i)
			{
				if (rightToLeft) x -= run->glyphAdvances[i];
				Slot const& s = owner.Letter(*run, run->glyphIndices[i]);
				float const ox = run->glyphOffsets ? run->glyphOffsets[i].advanceOffset * (rightToLeft ? -1 : 1) : 0;
				float const oy = run->glyphOffsets ? -run->glyphOffsets[i].ascenderOffset : 0;
				float const k = run->fontEmSize / Em;
				if (s.width > 0)
					shape.glyphs.push_back({ (x + ox - middleX) / Em + s.x * k, (y + oy - middleY) / Em + s.y * k, s.width * k, s.height * k, s.u0, s.v0, s.u1, s.v1, (y + oy - middleY) / Em });
				if (!rightToLeft) x += run->glyphAdvances[i];
			}
			return S_OK;
		}
		catch (...) { return winrt::to_hresult(); }
	};

	Glyphs::Glyphs() : m_pixels(size_t(AtlasSize) * AtlasSize), m_y(MarkCell)
	{
		DrawMarkShapes(m_pixels.data());
		winrt::check_hresult(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(m_factory.put())));
		for (int strong = 0; strong < 2; ++strong)
		{
			winrt::check_hresult(m_factory->CreateTextFormat(L"Segoe UI", nullptr, strong ? DWRITE_FONT_WEIGHT_SEMI_BOLD : DWRITE_FONT_WEIGHT_NORMAL,
				DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, Em, L"", m_formats[strong].put()));
			winrt::check_hresult(m_formats[strong]->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_CENTER));
		}
	}

	Shape const& Glyphs::Get(std::string const& text, bool strong, bool wrap)
	{
		std::string key = text;
		key.push_back(char(1 + strong + 2 * wrap));
		auto const [it, isNew] = m_shapes.try_emplace(std::move(key));
		Shape& shape = it->second;
		if (!isNew) return shape;

		auto const wide = winrt::to_hstring(wrap ? InLines(text) : text);
		winrt::com_ptr<IDWriteTextLayout> layout;
		winrt::check_hresult(m_factory->CreateTextLayout(wide.c_str(), wide.size(), m_formats[strong].get(), Em * 200, Em * 20, layout.put()));
		DWRITE_TEXT_METRICS m{};
		winrt::check_hresult(layout->GetMetrics(&m));
		shape.width = m.width / Em;
		shape.height = m.height / Em;
		auto const renderer = winrt::make<Renderer>(*this, shape, m.left + m.width / 2, m.top + m.height / 2);
		winrt::check_hresult(layout->Draw(nullptr, renderer.get(), 0, 0));
		return shape;
	}

	Glyphs::Slot const& Glyphs::Letter(DWRITE_GLYPH_RUN const& run, uint16_t index)
	{
		auto const [it, isNew] = m_letters.try_emplace({ run.fontFace, index });
		Slot& slot = it->second;
		if (!isNew) return slot;
		winrt::com_ptr<IDWriteFontFace> face;
		face.copy_from(run.fontFace);
		m_faces.push_back(std::move(face));

		DWRITE_GLYPH_RUN one{};
		one.fontFace = run.fontFace;
		one.fontEmSize = Em * Fine;
		one.glyphCount = 1;
		one.glyphIndices = &index;
		winrt::com_ptr<IDWriteGlyphRunAnalysis> analysis;
		winrt::check_hresult(m_factory->CreateGlyphRunAnalysis(&one, 1, nullptr, DWRITE_RENDERING_MODE_ALIASED, DWRITE_MEASURING_MODE_NATURAL, 0, 0, analysis.put()));
		RECT box{};
		winrt::check_hresult(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_ALIASED_1x1, &box));
		int const gw = box.right - box.left, gh = box.bottom - box.top;
		if (gw <= 0 || gh <= 0) return slot; // a space
		std::vector<uint8_t> ink(size_t(gw) * gh);
		winrt::check_hresult(analysis->CreateAlphaTexture(DWRITE_TEXTURE_ALIASED_1x1, &box, ink.data(), uint32_t(ink.size())));

		// The box in pixels of the texture.
		auto const down = [](int v) { return v >= 0 ? v / Fine : -((Fine - 1 - v) / Fine); };
		int const left = down(box.left) - Padding, top = down(box.top) - Padding;
		int const w = -down(-box.right) + Padding - left, h = -down(-box.bottom) + Padding - top;
		if (m_x + w > AtlasSize) { m_x = 0; m_y += m_row; m_row = 0; }
		if (w > AtlasSize || m_y + h > AtlasSize) return slot; // full: MakeRoom comes before the next placement

		int const fw = w * Fine, fh = h * Fine;
		std::vector<double> outside(size_t(fw) * fh, 1e20), inside(size_t(fw) * fh, 0);
		for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x)
		{
			if (!ink[size_t(y) * gw + x]) continue;
			size_t const at = size_t(box.top - top * Fine + y) * fw + (box.left - left * Fine + x);
			outside[at] = 0;
			inside[at] = 1e20;
		}
		Distances(outside, fw, fh);
		Distances(inside, fw, fh);
		for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
		{
			// Between the middles of two pixels; the outline runs half a pixel before the nearest one.
			size_t const at = size_t(y * Fine + Fine / 2) * fw + x * Fine + Fine / 2;
			double const o = std::sqrt(outside[at]), i = std::sqrt(inside[at]), d = (o > 0 ? o - 0.5 : 0.5 - i) / Fine;
			m_pixels[size_t(m_y + y) * AtlasSize + m_x + x] = uint8_t(std::lround(std::clamp(127.5 - d * 127.5 / Radius, 0.0, 255.0)));
		}
		constexpr float t = 1.0f / AtlasSize;
		slot = { left / Em, top / Em, w / Em, h / Em, m_x * t, m_y * t, (m_x + w) * t, (m_y + h) * t };
		m_changedTop = std::min(m_changedTop, m_y);
		m_changedBottom = std::max(m_changedBottom, m_y + h);
		m_x += w;
		m_row = std::max(m_row, h);
		return slot;
	}

	void Glyphs::MakeRoom()
	{
		if (m_y < AtlasSize * 4 / 5 && m_shapes.size() < 4000) return;
		Log(L"names: the letter texture starts again after %zu letters", m_letters.size());
		m_shapes.clear();
		m_letters.clear();
		m_faces.clear();
		m_x = m_row = 0;
		m_y = MarkCell; // below the marks
	}

	std::pair<int, int> Glyphs::TakeChanged()
	{
		std::pair<int, int> const rows{ m_changedTop, std::max(m_changedTop, m_changedBottom) };
		m_changedTop = AtlasSize;
		m_changedBottom = 0;
		return rows;
	}
}
