#include "Renderer.h"
#include "Glyphs.h"
#include "Log.h"
#include "FillVS.h"
#include "FillPS.h"
#include "WallVS.h"
#include "WallPS.h"
#include "LineVS.h"
#include "LinePS.h"
#include "NameVS.h"
#include "NamePS.h"

using winrt::check_hresult;

namespace carto
{
	Renderer::Renderer(bool basic)
	{
		D3D_FEATURE_LEVEL const levels[]{ D3D_FEATURE_LEVEL_11_0, D3D_FEATURE_LEVEL_10_1, D3D_FEATURE_LEVEL_10_0, D3D_FEATURE_LEVEL_9_3 };
		uint32_t const skip = basic ? 3 : 0;
		auto const create = [&](D3D_DRIVER_TYPE type) {
			return D3D11CreateDevice(nullptr, type, nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels + skip, ARRAYSIZE(levels) - skip,
				D3D11_SDK_VERSION, m_device.put(), nullptr, m_context.put());
		};
		Log(L"graphics: making the device");
		if (HRESULT const hr = create(D3D_DRIVER_TYPE_HARDWARE); FAILED(hr))
		{
			Log(L"graphics: no hardware device, 0x%08X; using software", static_cast<uint32_t>(hr));
			check_hresult(create(D3D_DRIVER_TYPE_WARP));
		}

		auto const dxgi = m_device.as<IDXGIDevice1>();
		check_hresult(dxgi->SetMaximumFrameLatency(1));
		winrt::com_ptr<IDXGIAdapter> adapter;
		check_hresult(dxgi->GetAdapter(adapter.put()));
		DXGI_ADAPTER_DESC about{};
		check_hresult(adapter->GetDesc(&about));
		uint32_t const level = m_device->GetFeatureLevel();
		m_adapter = std::wstring(about.Description) + L", level " + std::to_wstring(level >> 12) + L"_" + std::to_wstring(level >> 8 & 15);

		Log(L"graphics: %ls, id %04X:%04X, %zu MB own memory, %zu MB shared", m_adapter.c_str(), about.VendorId, about.DeviceId, about.DedicatedVideoMemory >> 20, about.SharedSystemMemory >> 20);

		winrt::com_ptr<IDXGIFactory2> factory;
		check_hresult(adapter->GetParent(IID_PPV_ARGS(factory.put())));
		DXGI_SWAP_CHAIN_DESC1 chain{};
		chain.Width = m_width;
		chain.Height = m_height;
		chain.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
		chain.SampleDesc.Count = 1;
		chain.BufferUsage = DXGI_USAGE_RENDER_TARGET_OUTPUT;
		chain.BufferCount = 2;
		chain.SwapEffect = DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
		chain.AlphaMode = DXGI_ALPHA_MODE_IGNORE;
		check_hresult(factory->CreateSwapChainForComposition(m_device.get(), &chain, nullptr, m_chain.put()));

		Log(L"graphics: swap chain made; shaders next");
		check_hresult(m_device->CreateVertexShader(g_FillVS, sizeof g_FillVS, nullptr, m_fillVS.put()));
		check_hresult(m_device->CreatePixelShader(g_FillPS, sizeof g_FillPS, nullptr, m_fillPS.put()));
		check_hresult(m_device->CreateVertexShader(g_WallVS, sizeof g_WallVS, nullptr, m_wallVS.put()));
		check_hresult(m_device->CreatePixelShader(g_WallPS, sizeof g_WallPS, nullptr, m_wallPS.put()));
		check_hresult(m_device->CreateVertexShader(g_LineVS, sizeof g_LineVS, nullptr, m_lineVS.put()));
		check_hresult(m_device->CreatePixelShader(g_LinePS, sizeof g_LinePS, nullptr, m_linePS.put()));
		check_hresult(m_device->CreateVertexShader(g_NameVS, sizeof g_NameVS, nullptr, m_nameVS.put()));
		check_hresult(m_device->CreatePixelShader(g_NamePS, sizeof g_NamePS, nullptr, m_namePS.put()));

		D3D11_INPUT_ELEMENT_DESC const shape[]{
			{ "POSITION", 0, DXGI_FORMAT_R16G16_SINT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "DATA", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, 4, D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
		check_hresult(m_device->CreateInputLayout(shape, ARRAYSIZE(shape), g_LineVS, sizeof g_LineVS, m_shapeLayout.put()));
		D3D11_INPUT_ELEMENT_DESC const name[]{
			{ "POSITION", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(LabelVertex, ax), D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "OFFSET", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(LabelVertex, ox), D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "TEXCOORD", 0, DXGI_FORMAT_R32G32_FLOAT, 0, offsetof(LabelVertex, u), D3D11_INPUT_PER_VERTEX_DATA, 0 },
			{ "DATA", 0, DXGI_FORMAT_R8G8B8A8_UINT, 0, offsetof(LabelVertex, turns), D3D11_INPUT_PER_VERTEX_DATA, 0 },
		};
		check_hresult(m_device->CreateInputLayout(name, ARRAYSIZE(name), g_NameVS, sizeof g_NameVS, m_nameLayout.put()));

		Log(L"graphics: shaders made; states and textures next");
		CD3D11_BLEND_DESC blend(D3D11_DEFAULT);
		blend.RenderTarget[0].BlendEnable = TRUE;
		blend.RenderTarget[0].SrcBlend = D3D11_BLEND_SRC_ALPHA;
		blend.RenderTarget[0].DestBlend = D3D11_BLEND_INV_SRC_ALPHA;
		blend.RenderTarget[0].SrcBlendAlpha = D3D11_BLEND_ONE;
		blend.RenderTarget[0].DestBlendAlpha = D3D11_BLEND_INV_SRC_ALPHA;
		check_hresult(m_device->CreateBlendState(&blend, m_blend.put()));
		CD3D11_RASTERIZER_DESC raster(D3D11_DEFAULT);
		raster.CullMode = D3D11_CULL_NONE;
		check_hresult(m_device->CreateRasterizerState(&raster, m_raster.put()));
		raster.CullMode = D3D11_CULL_BACK;
		check_hresult(m_device->CreateRasterizerState(&raster, m_frontOnly.put()));
		CD3D11_SAMPLER_DESC sampler(D3D11_DEFAULT);
		check_hresult(m_device->CreateSamplerState(&sampler, m_sampler.put()));
		CD3D11_BUFFER_DESC const constants(sizeof(Constants), D3D11_BIND_CONSTANT_BUFFER);
		check_hresult(m_device->CreateBuffer(&constants, nullptr, m_constantBuffer.put()));
		CD3D11_TEXTURE2D_DESC const atlas(DXGI_FORMAT_A8_UNORM, Glyphs::AtlasSize, Glyphs::AtlasSize, 1, 1);
		check_hresult(m_device->CreateTexture2D(&atlas, nullptr, m_atlas.put()));
		check_hresult(m_device->CreateShaderResourceView(m_atlas.get(), nullptr, m_atlasView.put()));

		std::vector<uint16_t> quads;
		for (uint32_t i = 0; i + 3 < 65535; i += 4) for (uint32_t const k : { 0, 1, 2, 2, 1, 3 }) quads.push_back(uint16_t(i + k));
		m_quadIndices = MakeBuffer(quads.data(), quads.size() * 2, D3D11_BIND_INDEX_BUFFER);
		CD3D11_BUFFER_DESC const marks(uint32_t(MostMarks * sizeof(LabelVertex)), D3D11_BIND_VERTEX_BUFFER);
		check_hresult(m_device->CreateBuffer(&marks, nullptr, m_markVertices.put()));
		Log(L"graphics: ready");
	}

	winrt::com_ptr<ID3D11Buffer> Renderer::MakeBuffer(void const* data, size_t size, uint32_t bind) const
	{
		CD3D11_BUFFER_DESC const desc(uint32_t(size), bind, D3D11_USAGE_IMMUTABLE);
		D3D11_SUBRESOURCE_DATA const from{ data, 0, 0 };
		winrt::com_ptr<ID3D11Buffer> buffer;
		check_hresult(m_device->CreateBuffer(&desc, &from, buffer.put()));
		return buffer;
	}

	GpuTile Renderer::Upload(TileMesh mesh) const
	{
		GpuTile tile;
		if (!mesh.indices.empty())
		{
			size_t const v = mesh.vertices.size() * sizeof(Vertex), i = mesh.indices.size() * 2;
			tile.vertices = MakeBuffer(mesh.vertices.data(), v, D3D11_BIND_VERTEX_BUFFER);
			tile.indices = MakeBuffer(mesh.indices.data(), i, D3D11_BIND_INDEX_BUFFER);
			tile.bytes = v + i;
		}
		tile.bytes += mesh.pois.size() * sizeof(Poi) + mesh.numbers.size() * sizeof(HouseNumber) + mesh.poiText.size();
		mesh.vertices = {};
		mesh.indices = {};
		tile.mesh = std::make_shared<TileMesh const>(std::move(mesh));
		return tile;
	}

	void Renderer::SetLabels(LabelSet set)
	{
		if (set.vertices.size() > 65532) set.vertices.resize(65532);
		m_nameVertices = set.vertices.empty() ? nullptr : MakeBuffer(set.vertices.data(), set.vertices.size() * sizeof(LabelVertex), D3D11_BIND_VERTEX_BUFFER);
		m_labels = std::move(set);
	}

	void Renderer::SetAtlas(std::vector<uint8_t> const& rows, int top, int bottom)
	{
		D3D11_BOX const box{ 0, uint32_t(top), 0, uint32_t(Glyphs::AtlasSize), uint32_t(bottom), 1 };
		m_context->UpdateSubresource(m_atlas.get(), 0, &box, rows.data(), Glyphs::AtlasSize, 0);
	}

	void Renderer::Resize(uint32_t width, uint32_t height, float scaleX, float scaleY)
	{
		m_width = std::max(1u, width);
		m_height = std::max(1u, height);
		Log(L"graphics: %ux%u pixels, scale %.2f %.2f", m_width, m_height, scaleX, scaleY);
		m_context->OMSetRenderTargets(0, nullptr, nullptr);
		m_target = nullptr;
		m_depth = nullptr;
		m_context->Flush();
		check_hresult(m_chain->ResizeBuffers(2, m_width, m_height, DXGI_FORMAT_B8G8R8A8_UNORM, 0));
		// The panel counts in DIPs, the buffer in pixels.
		DXGI_MATRIX_3X2_F const inverse{ 1 / scaleX, 0, 0, 1 / scaleY, 0, 0 };
		check_hresult(m_chain.as<IDXGISwapChain2>()->SetMatrixTransform(&inverse));
	}

	void Renderer::SetMatrix(Mat3 const& m)
	{
		for (int i = 0; i < 3; ++i) for (int j = 0; j < 3; ++j) m_constants.rows[i][j] = float(m.m[i * 3 + j]);
	}

	void Renderer::Apply()
	{
		m_context->UpdateSubresource(m_constantBuffer.get(), 0, nullptr, &m_constants, 0, 0);
	}

	void Renderer::Draw(Camera const& camera, std::vector<std::pair<TileId, GpuTile const*>> const& tiles, Theme const& theme, std::vector<LabelVertex> const& marks, size_t below, uint32_t layers, bool walls, float fresh)
	{
		auto* const c = m_context.get();
		if (!m_target)
		{
			winrt::com_ptr<ID3D11Texture2D> back;
			check_hresult(m_chain->GetBuffer(0, IID_PPV_ARGS(back.put())));
			check_hresult(m_device->CreateRenderTargetView(back.get(), nullptr, m_target.put()));
		}
		m_drawCalls = 0;
		ID3D11RenderTargetView* const target = m_target.get();
		c->OMSetRenderTargets(1, &target, nullptr); // a flip lets go of it
		c->ClearRenderTargetView(target, &theme.land.r);
		CD3D11_VIEWPORT const viewport(0.f, 0.f, float(m_width), float(m_height));
		c->RSSetViewports(1, &viewport);
		c->RSSetState(m_raster.get());
		c->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
		ID3D11Buffer* const constants = m_constantBuffer.get();
		c->VSSetConstantBuffers(0, 1, &constants);
		c->PSSetConstantBuffers(0, 1, &constants);

		auto const pass = [&](Line line, float width) {
			for (auto const& [id, tile] : tiles)
			{
				auto const& batches = tile->mesh->batches;
				bool bound = false;
				for (auto const& b : batches)
				{
					if (b.line != line) continue;
					if (!bound)
					{
						ID3D11Buffer* const vertices = tile->vertices.get();
						uint32_t const stride = sizeof(Vertex), offset = 0;
						c->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
						c->IASetIndexBuffer(tile->indices.get(), DXGI_FORMAT_R16_UINT, 0);
						SetMatrix(camera.TileToClip(id.z, id.x, id.y));
						m_constants.size[0] = float(width * camera.dpi / 2 * TileExtent * std::exp2(id.z) / camera.Scale());
						Apply();
						bound = true;
					}
					c->DrawIndexed(b.indexCount, b.firstIndex, int32_t(b.baseVertex));
					++m_drawCalls;
				}
			}
		};

		c->IASetInputLayout(m_shapeLayout.get());
		c->OMSetBlendState(nullptr, nullptr, ~0u);
		c->VSSetShader(m_fillVS.get(), nullptr, 0);
		c->PSSetShader(m_fillPS.get(), nullptr, 0);
		std::copy(theme.fills.begin(), theme.fills.end(), m_constants.palette);
		pass(Line::None, 0);
		if (layers & Layers::Buildings) pass(Line::Buildings, 0);
		pass(Line::Platforms, 0); // also those under the roof of a station

		c->OMSetBlendState(m_blend.get(), nullptr, ~0u);
		c->VSSetShader(m_lineVS.get(), nullptr, 0);
		c->PSSetShader(m_linePS.get(), nullptr, 0);
		LinePasses passes;
		for (size_t i = 0, n = GetLinePasses(theme, camera.zoom, passes, layers); i < n; ++i)
		{
			// A line thinner than a pixel is drawn one pixel wide and fainter.
			float const least = float(1 / camera.dpi), width = passes[i].width;
			m_constants.color = passes[i].color;
			m_constants.color.a *= std::min(1.f, width / least);
			pass(passes[i].line, std::max(width, least));
		}

		if (walls && camera.Rise() > 0 && (layers & Layers::Buildings)) DrawWalls(camera, tiles, theme);

		if (!m_nameVertices && marks.empty()) return;
		c->IASetInputLayout(m_nameLayout.get());
		c->VSSetShader(m_nameVS.get(), nullptr, 0);
		c->PSSetShader(m_namePS.get(), nullptr, 0);
		ID3D11ShaderResourceView* const view = m_atlasView.get();
		ID3D11SamplerState* const sampler = m_sampler.get();
		c->PSSetShaderResources(0, 1, &view);
		c->PSSetSamplers(0, 1, &sampler);
		c->IASetIndexBuffer(m_quadIndices.get(), DXGI_FORMAT_R16_UINT, 0);
		SetMatrix(camera.PlaneToClip());
		m_constants.turn[2] = 2.f / m_width;
		m_constants.turn[3] = -2.f / m_height;
		m_constants.color = theme.halo;
		m_constants.palette[0] = theme.text;
		m_constants.palette[1] = theme.mutedText;
		m_constants.palette[2] = theme.waterText;
		m_constants.palette[3] = theme.accent;
		m_constants.palette[4] = m_constants.palette[5] = theme.here;
		m_constants.palette[5].a = 0.2f;
		auto const Mix = [](float a, float b) { return a * 0.5f + b * 0.5f; };
		m_constants.palette[size_t(MarkColor::Other)] = { Mix(theme.here.r, theme.land.r), Mix(theme.here.g, theme.land.g), Mix(theme.here.b, theme.land.b) };
		auto const Fade = [](float a, float b) { return a * 0.7f + b * 0.3f; };
		m_constants.palette[size_t(MarkColor::Faint)] = { Fade(theme.mutedText.r, theme.land.r), Fade(theme.mutedText.g, theme.land.g), Fade(theme.mutedText.b, theme.land.b) };
		std::copy(theme.kinds.begin(), theme.kinds.end(), m_constants.palette + size_t(MarkColor::Kinds));
		m_constants.palette[size_t(MarkColor::White)] = { 1, 1, 1 };
		auto const Ride = [](uint32_t rgb) { return Color{ float(rgb >> 16) / 255, float(rgb >> 8 & 255) / 255, float(rgb & 255) / 255 }; };
		constexpr uint32_t rides[]{ 0, 0xD0342C, 0x2E8B3D, 0x2F6FDE, 0xE0701A, 0x8E4FC2, 0x1593B5, 0x6D7580 }; // as in the app's LineColor
		for (size_t i = 1; i < std::size(rides); ++i) m_constants.palette[size_t(MarkColor::Rides) + i] = Ride(rides[i]);
		m_constants.palette[size_t(MarkColor::Rides)] = theme.mutedText;
		m_constants.palette[size_t(MarkColor::SignBlue)] = Ride(0x0052A5); // as in the app's Shield
		m_constants.palette[size_t(MarkColor::SignYellow)] = Ride(0xFAC800);
		m_constants.palette[size_t(MarkColor::SignInk)] = {};
		// The kinds are bright on a dark map, where white would not stand out on them.
		auto const& kind = theme.kinds[size_t(Category::Stops) - 1];
		m_constants.palette[size_t(MarkColor::OnKind)] = kind.r * 0.3f + kind.g * 0.6f + kind.b * 0.1f > 0.5f ? Color{ 0.05f, 0.07f, 0.09f } : Color{ 1, 1, 1 };
		auto const draw = [&](ID3D11Buffer* vertices, size_t first, size_t count, Point center, double zoom, double bearing) {
			uint32_t const stride = sizeof(LabelVertex), offset = 0;
			c->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
			m_constants.size[0] = float(std::exp2(camera.zoom - zoom));
			m_constants.size[1] = float((center.x - camera.center.x) * camera.Scale());
			m_constants.size[2] = float((center.y - camera.center.y) * camera.Scale());
			m_constants.size[3] = fresh;
			m_constants.turn[0] = float(std::cos(camera.bearing - bearing));
			m_constants.turn[1] = float(std::sin(camera.bearing - bearing));
			Apply();
			c->DrawIndexed(uint32_t(count / 4 * 6), 0, int32_t(first));
			++m_drawCalls;
		};
		size_t const count = std::min(marks.size(), MostMarks);
		below = std::min(below, count);
		if (count)
		{
			D3D11_BOX const box{ 0, 0, 0, uint32_t(count * sizeof(LabelVertex)), 1, 1 };
			c->UpdateSubresource(m_markVertices.get(), 0, &box, marks.data(), 0, 0);
		}
		if (below) draw(m_markVertices.get(), 0, below, camera.center, camera.zoom, camera.bearing);
		if (m_nameVertices) draw(m_nameVertices.get(), 0, m_labels.vertices.size(), m_labels.center, m_labels.zoom, m_labels.bearing);
		if (count > below) draw(m_markVertices.get(), below, count - below, camera.center, camera.zoom, camera.bearing);
	}

	void Renderer::DrawWalls(Camera const& camera, std::vector<std::pair<TileId, GpuTile const*>> const& tiles, Theme const& theme)
	{
		auto* const c = m_context.get();
		if (!m_depth)
		{
			CD3D11_TEXTURE2D_DESC const desc(DXGI_FORMAT_D16_UNORM, m_width, m_height, 1, 1, D3D11_BIND_DEPTH_STENCIL);
			winrt::com_ptr<ID3D11Texture2D> texture;
			check_hresult(m_device->CreateTexture2D(&desc, nullptr, texture.put()));
			check_hresult(m_device->CreateDepthStencilView(texture.get(), nullptr, m_depth.put()));
		}
		ID3D11RenderTargetView* const target = m_target.get();
		c->ClearDepthStencilView(m_depth.get(), D3D11_CLEAR_DEPTH, 1, 0);
		c->OMSetRenderTargets(1, &target, m_depth.get());
		c->OMSetBlendState(nullptr, nullptr, ~0u);
		c->RSSetState(m_frontOnly.get());
		c->VSSetShader(m_wallVS.get(), nullptr, 0);
		c->PSSetShader(m_wallPS.get(), nullptr, 0);

		Point low{ 1, 1 }, high{};
		for (Point const corner : { Point{}, Point{ camera.width, 0 }, Point{ 0, camera.height }, Point{ camera.width, camera.height } })
		{
			Point const p = camera.ToWorld(corner);
			low = { std::min(low.x, p.x), std::min(low.y, p.y) };
			high = { std::max(high.x, p.x), std::max(high.y, p.y) };
		}
		// From the color of the flat ones, so that nothing jumps when they begin to rise.
		float const rise = float(camera.Rise());
		auto const& flat = theme.fills[size_t(Fill::Building)];
		m_constants.color = { flat.r + (theme.roof.r - flat.r) * rise, flat.g + (theme.roof.g - flat.g) * rise, flat.b + (theme.roof.b - flat.b) * rise };
		auto const up = camera.UpToClip();
		for (auto const& [id, tile] : tiles)
		{
			double const cells = std::exp2(id.z) * CellsAcross;
			bool bound = false;
			for (auto const& b : tile->mesh->batches)
			{
				if (b.line != Line::Walls) continue;
				// Half a cell more on each side: houses reach into the next one, and high ones into the view from outside.
				double const x = double(id.x) * CellsAcross + b.cell % CellsAcross, y = double(id.y) * CellsAcross + b.cell / CellsAcross;
				if (x + 1.5 < low.x * cells || x - 0.5 > high.x * cells || y + 1.5 < low.y * cells || y - 0.5 > high.y * cells) continue;
				if (!bound)
				{
					ID3D11Buffer* const vertices = tile->vertices.get();
					uint32_t const stride = sizeof(Vertex), offset = 0;
					c->IASetVertexBuffers(0, 1, &vertices, &stride, &offset);
					c->IASetIndexBuffer(tile->indices.get(), DXGI_FORMAT_R16_UINT, 0);
					SetMatrix(camera.TileToClip(id.z, id.x, id.y));
					for (int i = 0; i < 3; ++i) m_constants.rows[i][3] = float(up[i] * camera.PixelsPerMeter()) * rise;
					m_constants.size[0] = float(camera.PixelsPerMeter() * TileExtent * std::exp2(id.z) / camera.Scale());
					m_constants.size[1] = float(camera.Distance() / 16);
					Apply();
					bound = true;
				}
				c->DrawIndexed(b.indexCount, b.firstIndex, int32_t(b.baseVertex));
				++m_drawCalls;
			}
		}
		c->OMSetRenderTargets(1, &target, nullptr);
		c->OMSetBlendState(m_blend.get(), nullptr, ~0u);
		c->RSSetState(m_raster.get());
	}

	void Renderer::Trim()
	{
		m_context->ClearState();
		m_device.as<IDXGIDevice3>()->Trim();
	}
}
