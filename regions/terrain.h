// Heights of the ground, for the slopes of the roads: tiles of Mapterhorn (https://mapterhorn.com), which puts the open laser
// surveys of many countries on one grid. In Saxony that is the DGM1 of GeoSN (dl-de/by-2-0). At zoom 12 a pixel is about 12 m.
#pragma once
#include <webp/decode.h>
#include <cstdlib>
#include <filesystem>
#include <set>

struct Terrain
{
	static constexpr int Zoom = 12, Size = 512;
	string folder; // keeps the tiles; empty: no heights
	std::map<std::pair<int, int>, std::vector<uint16_t>> tiles; // decimeters above -500 m

	static std::pair<int, int> TileOf(Point p) { return { int(p.x * (1 << Zoom)), int(p.y * (1 << Zoom)) }; }

	void Load(std::set<std::pair<int, int>> const& wanted)
	{
		if (folder.empty()) return;
		std::filesystem::create_directories(folder);
		auto const Path = [&](std::pair<int, int> t) { return folder + "/" + std::to_string(Zoom) + "-" + std::to_string(t.first) + "-" + std::to_string(t.second) + ".webp"; };
		size_t missing = 0;
		{
			std::ofstream list(folder + "/list");
			for (auto const& t : wanted)
				if (!std::filesystem::exists(Path(t)))
				{
					++missing;
					list << "url = \"https://tiles.mapterhorn.com/" << Zoom << "/" << t.first << "/" << t.second << ".webp\"\noutput = \"" << Path(t) << "\"\n";
				}
		}
		if (missing && std::system(("curl -sfL --retry 3 --parallel --parallel-max 6 -K '" + folder + "/list'").c_str())) std::cerr << "some heights could not be loaded\n";
		std::filesystem::remove(folder + "/list");
		for (auto const& t : wanted)
		{
			std::ifstream file(Path(t), std::ios::binary);
			std::vector<char> const data{ std::istreambuf_iterator<char>(file), {} };
			int width = 0, height = 0;
			auto* const rgb = WebPDecodeRGB(reinterpret_cast<uint8_t const*>(data.data()), data.size(), &width, &height);
			if (rgb && width == Size && height == Size)
			{
				auto& tile = tiles[t];
				tile.resize(size_t(Size) * Size);
				for (size_t i = 0; i < tile.size(); ++i) tile[i] = uint16_t(std::clamp((rgb[i * 3] * 256. + rgb[i * 3 + 1] + rgb[i * 3 + 2] / 256. - 32768 + 500) * 10, 0., 65535.));
			}
			WebPFree(rgb);
		}
		printf("heights: %zu of %zu tiles, %zu of them new\n", tiles.size(), wanted.size(), missing);
		if (tiles.size() * 100 < wanted.size() * 99) throw std::runtime_error("too many tiles with heights are missing");
	}

	// In meters; NaN where it is not known. At a tile's edge up to half a pixel beside the place.
	double At(Point p) const
	{
		auto const it = tiles.find(TileOf(p));
		if (it == tiles.end()) return std::nan("");
		double const n = 1 << Zoom, x = std::clamp((p.x * n - it->first.first) * Size - 0.5, 0., Size - 1.001), y = std::clamp((p.y * n - it->first.second) * Size - 0.5, 0., Size - 1.001);
		size_t const i = size_t(y) * Size + size_t(x);
		double const u = x - std::floor(x), v = y - std::floor(y);
		auto const& t = it->second;
		return ((t[i] * (1 - u) + t[i + 1] * u) * (1 - v) + (t[i + Size] * (1 - u) + t[i + Size + 1] * u) * v) / 10 - 500;
	}
};
