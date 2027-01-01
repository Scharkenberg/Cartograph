#include "Glyphs.h"
#include "Log.h"
#include <cmath>

namespace carto
{
	namespace
	{
		constexpr float Em = 32;      // size of the letters in the texture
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
					shape.glyphs.push_back({ (x + ox - middleX) / Em + s.x * k, (y + oy - middleY) / Em + s.y * k, s.width * k, s.height * k, s.u0, s.v0, s.u1, s.v1 });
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

		auto const wide = winrt::to_hstring(text);
		winrt::com_ptr<IDWriteTextLayout> layout;
		winrt::check_hresult(m_factory->CreateTextLayout(wide.c_str(), wide.size(), m_formats[strong].get(), wrap ? Em * 9 : Em * 200, Em * 20, layout.put()));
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
		one.fontEmSize = Em;
		one.glyphCount = 1;
		one.glyphIndices = &index;
		winrt::com_ptr<IDWriteGlyphRunAnalysis> analysis;
		winrt::check_hresult(m_factory->CreateGlyphRunAnalysis(&one, 1, nullptr, DWRITE_RENDERING_MODE_NATURAL_SYMMETRIC, DWRITE_MEASURING_MODE_NATURAL, 0, 0, analysis.put()));
		RECT box{};
		winrt::check_hresult(analysis->GetAlphaTextureBounds(DWRITE_TEXTURE_CLEARTYPE_3x1, &box));
		int const gw = box.right - box.left, gh = box.bottom - box.top;
		if (gw <= 0 || gh <= 0) return slot; // a space
		std::vector<uint8_t> coverage(size_t(gw) * gh * 3);
		winrt::check_hresult(analysis->CreateAlphaTexture(DWRITE_TEXTURE_CLEARTYPE_3x1, &box, coverage.data(), uint32_t(coverage.size())));

		int const w = gw + 2 * Padding, h = gh + 2 * Padding;
		if (m_x + w > AtlasSize) { m_x = 0; m_y += m_row; m_row = 0; }
		if (w > AtlasSize || m_y + h > AtlasSize) return slot; // full: MakeRoom comes before the next placement

		// Partly covered pixels say where within them the outline runs (TinySDF's way).
		std::vector<double> outside(size_t(w) * h, 1e20), inside(size_t(w) * h, 0);
		for (int y = 0; y < gh; ++y) for (int x = 0; x < gw; ++x)
		{
			uint8_t const* p = &coverage[(size_t(y) * gw + x) * 3];
			double const a = (p[0] + p[1] + p[2]) / 765.0;
			if (a == 0) continue;
			size_t const at = size_t(y + Padding) * w + x + Padding;
			double const d = 0.5 - a;
			outside[at] = a >= 1 ? 0 : d > 0 ? d * d : 0;
			inside[at] = a >= 1 ? 1e20 : d < 0 ? d * d : 0;
		}
		Distances(outside, w, h);
		Distances(inside, w, h);
		for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x)
		{
			size_t const at = size_t(y) * w + x;
			double const d = std::sqrt(outside[at]) - std::sqrt(inside[at]);
			m_pixels[size_t(m_y + y) * AtlasSize + m_x + x] = uint8_t(std::clamp(std::lround(127.5 - d * 127.5 / Radius), 0L, 255L));
		}
		constexpr float t = 1.0f / AtlasSize;
		slot = { (box.left - Padding) / Em, (box.top - Padding) / Em, w / Em, h / Em, m_x * t, m_y * t, (m_x + w) * t, (m_y + h) * t };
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
