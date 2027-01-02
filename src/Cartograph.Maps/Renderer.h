// Draws the map with Direct3D 11. A tile's triangles are uploaded once; a moving map changes constants only.
#pragma once
#include "Common.h"
#include "core/Labels.h"

namespace carto
{
	struct GpuTile
	{
		winrt::com_ptr<ID3D11Buffer> vertices, indices;
		std::shared_ptr<TileMesh const> mesh; // batches and names only
		size_t bytes{};
	};

	struct Renderer
	{
		// basic: no more than feature level 9_3, as on the oldest phones.
		explicit Renderer(bool basic);

		GpuTile Upload(TileMesh mesh) const; // from any thread
		void SetLabels(LabelSet set);
		void SetAtlas(std::vector<uint8_t> const& rows, int top, int bottom); // full rows, from top on

		void Resize(uint32_t width, uint32_t height, float scaleX, float scaleY);
		void Draw(Camera const& camera, std::vector<std::pair<TileId, GpuTile const*>> const& tiles, Theme const& theme, std::vector<LabelVertex> const& marks, size_t below, uint32_t layers, bool walls, float fresh); // below: how many of the marks the names lie on; fresh: how much of the new names is there
		HRESULT Present(uint32_t interval) { return m_chain->Present(interval, 0); }
		void Trim();

		bool HasWalls() const { return m_device->GetFeatureLevel() > D3D_FEATURE_LEVEL_9_3; } // else the phone is too weak for them
		IDXGISwapChain1* Chain() const { return m_chain.get(); }
		std::wstring const& Adapter() const { return m_adapter; }
		uint32_t DrawCalls() const { return m_drawCalls; }

	private:
		static constexpr size_t MostMarks = 16384; // vertices
		struct Constants { float rows[3][4]; Color color; float size[4], turn[4]; Color palette[size_t(MarkColor::Count)]; };
		winrt::com_ptr<ID3D11Buffer> MakeBuffer(void const* data, size_t size, uint32_t bind) const;
		void SetMatrix(Mat3 const& m);
		void Apply();
		void DrawWalls(Camera const& camera, std::vector<std::pair<TileId, GpuTile const*>> const& tiles, Theme const& theme);

		winrt::com_ptr<ID3D11Device> m_device;
		winrt::com_ptr<ID3D11DeviceContext> m_context;
		winrt::com_ptr<IDXGISwapChain1> m_chain;
		winrt::com_ptr<ID3D11RenderTargetView> m_target;
		winrt::com_ptr<ID3D11DepthStencilView> m_depth; // only once there are walls
		winrt::com_ptr<ID3D11InputLayout> m_shapeLayout, m_nameLayout;
		winrt::com_ptr<ID3D11VertexShader> m_fillVS, m_wallVS, m_lineVS, m_nameVS;
		winrt::com_ptr<ID3D11PixelShader> m_fillPS, m_wallPS, m_linePS, m_namePS;
		winrt::com_ptr<ID3D11BlendState> m_blend;
		winrt::com_ptr<ID3D11RasterizerState> m_raster, m_frontOnly;
		winrt::com_ptr<ID3D11SamplerState> m_sampler;
		winrt::com_ptr<ID3D11Texture2D> m_atlas;
		winrt::com_ptr<ID3D11ShaderResourceView> m_atlasView;
		winrt::com_ptr<ID3D11Buffer> m_constantBuffer, m_nameVertices, m_markVertices, m_quadIndices;
		LabelSet m_labels;
		Constants m_constants{};
		std::wstring m_adapter;
		uint32_t m_width{ 16 }, m_height{ 16 }, m_drawCalls{};
	};
}
