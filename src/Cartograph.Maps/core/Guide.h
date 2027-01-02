// What a region knows beside its map: towns, streets with their house numbers, and places with address, opening hours, phone
// and website. regions/guide.cpp makes these files from OpenStreetMap. Everything lies in small gzip blocks, so that a search
// reads only a few of them.
//
// The file: GuideHead; blocks of items; blocks of words; the directory. Numbers are varints (signed ones zigzag), a text is
// its length and its bytes, and places are in steps of 2^-26 of the world, about half a meter.
//   directory: name, outline (polygons of rings of steps from the point before), kinds, towns (name, x, y), item blocks
//              (size, x, y, width, height), word blocks (size, first word). The blocks follow each other without gaps.
//              Then, in files since 2027, the sections: name, place counted from the directory's end, size. They follow the
//              roads (Roads.h); an app that does not know one of them leaves it alone.
//   section "places": its head's size in four bytes, the head, and a block for each block of items.
//              head: keys; what stations sell (how many, and each one's item as the step from the one before, and its bits);
//              sizes of the blocks, 0 for one with nothing.
//              blocks: items with more to tell: the step from the one before, how many, and each one's key and value.
//   items:     in the order of a curve that keeps neighbors together, PerBlock in each block. x and y in the block, kind,
//              name, town + 1; a road then has its postcode and its numbers (text, steps from the one before), any other place
//              a byte that says which of address (street, number, postcode), hours, phone and website follow.
//   words:     sorted; letters shared with the word before, the other letters, how many items, their size, and each item as
//              step << 4 | first word of the name << 3 | weight.
#pragma once
#include "Corridor.h"
#include "Index.h"
#include "Region.h"
#include <functional>
#include <memory>
#include <mutex>
#include <optional>

namespace carto
{
	struct GuideHead
	{
		static constexpr uint32_t Mark = 0x31474743; // "CGG1", changes with the format
		uint32_t mark{ Mark }, day{}, size{}, roads{}; // day: of the data, since 1970; size: of the directory; roads: see Roads.h
		uint64_t at{}; // of the directory
	};

	struct Details
	{
		std::string street, number, postcode, town, hours, phone, website;
		std::vector<std::pair<std::string, std::string>> more; // what else OpenStreetMap says, in its own words: "cuisine", "pizza"
		uint16_t energies{}; // of a station, see Energy
	};

	struct Guide
	{
		static constexpr uint32_t PerBlock = 128;
		static constexpr double Steps = 1 << 26;

		struct Section { uint64_t at; uint32_t size; };
		using Read = std::function<std::vector<uint8_t>(uint64_t at, uint32_t size)>;
		// Throws std::runtime_error when the file is none of these, and so do the others when it is damaged.
		explicit Guide(Read read);

		std::string const& Name() const { return m_name; }
		uint32_t Day() const { return m_day; }
		Outline const& Shape() const { return m_outline; }

		std::optional<Section> SectionOf(std::string_view name) const; // where it is in the file, when it has one

		// "prager str 12 dresden": every word can be cut off at its end, and a town or a house number may be among them.
		std::vector<Found> Find(std::string_view query, Point center, size_t most) const;
		// The place of this name right there. One without a name needs its kind.
		std::optional<Details> Lookup(Point at, std::string_view name, std::string_view kind = {}) const;

		// The house numbers of a street that Find found. At a border each region has some of them, and the street a bit elsewhere.
		std::vector<std::pair<std::string, Point>> NumbersOf(Point at, std::string_view street, std::string_view town) const;
		// The closest house number with its street and town, at most 80 m away, or else the closest place with a name.
		struct Close { std::string name, town; double meters; bool address; };
		std::optional<Close> Closest(Point at) const;
		// The house numbers in a part of the world. Some of a long road that begins more than 1.5 km away are left out.
		std::vector<std::pair<std::string, Point>> Numbers(Point from, Point to) const;

		// The places on a tile, for maps that end at a lower zoom than the one that has them all.
		void AddPlaces(TileId tile, TileMesh& to, Wanted only = {}) const;

		// The places along a line, of a category or with all these words in their name or kind.
		std::vector<Found> Along(Corridor const& corridor, Wanted wanted, std::string_view query) const;
		// The closest places of these kinds, at most so many meters away.
		std::vector<Found> Near(Point center, double meters, std::vector<std::string_view> const& kinds, Wanted category, size_t most) const; // of one of these kinds, or else of this category

	private:
		struct Town { std::string name; std::vector<std::string> words; Point at; };
		struct ItemBlock { uint64_t at; uint32_t size, x, y, width, height; };
		struct WordBlock { uint64_t at; uint32_t size; std::string first; };
		struct Hit { uint32_t item; float score; };
		struct Item;
		struct Place { Point at; uint32_t kind, town; Category category; uint16_t energies; std::string name; };

		// The places of a category in a block of items. Those of the last category stay in memory: a map that moves asks for
		// the same ones again and again.
		std::shared_ptr<std::vector<Place> const> PlacesOf(Category category, size_t block) const;
		std::vector<uint8_t> Block(uint64_t at, uint32_t size) const;
		std::vector<Item> Items(size_t block, bool numbers = true) const; // numbers: also those of the houses
		void OpenPlaces();
		uint16_t Sells(size_t item, Category own) const;
		std::vector<Hit> Having(std::string const& word) const; // by item, each once

		Read m_read;
		uint32_t m_day{};
		std::string m_name;
		Outline m_outline;
		std::vector<std::string> m_kinds;
		std::vector<Town> m_towns;
		std::vector<ItemBlock> m_items;
		std::vector<WordBlock> m_words;
		std::vector<std::pair<std::string, Section>> m_sections;
		std::vector<std::string> m_keys; // of the section "places"
		std::vector<std::pair<uint32_t, uint16_t>> m_sells; // by item
		std::vector<std::pair<uint64_t, uint32_t>> m_more; // place and size, for each block of items
		mutable std::mutex m_lock;
		mutable Category m_keptOf{};
		mutable std::vector<std::shared_ptr<std::vector<Place> const>> m_kept; // by block
	};

	// The words of a folded text: letters and digits.
	std::vector<std::string> Words(std::string_view folded);
}
