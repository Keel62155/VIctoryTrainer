#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

// These optional datasets trace back to shyncf-source/gta6-runtime-hashes.
// They are not included in the public-source candidate; a local import is supported.
#if !defined(SHVI_PUBLIC_CATALOGS) && __has_include("scenario_catalog.hpp")
#include "scenario_catalog.hpp"
#else
namespace vise_menu {
struct ScenarioCategoryInfo { const char* id; const char* label; const char* subtitle; const char* description; std::size_t count; };
struct ScenarioEntry { const char* raw_name; const char* display; const char* category; std::uint32_t hash; };
inline constexpr std::array<ScenarioCategoryInfo, 0> kScenarioCategories{};
inline constexpr std::array<ScenarioEntry, 0> kScenarioCatalog{};
}
#endif
#if !defined(SHVI_PUBLIC_CATALOGS) && __has_include("world_poi_catalog.hpp")
#include "world_poi_catalog.hpp"
#else
namespace vise_menu {
struct WorldPoiCategoryInfo { const char* id; const char* label; const char* subtitle; const char* description; std::size_t count; };
struct WorldPoiEntry { const char* name; const char* category; std::uint32_t label_hash; float x,y,z; };
inline constexpr std::array<WorldPoiCategoryInfo, 0> kWorldPoiCategories{};
inline constexpr std::array<WorldPoiEntry, 0> kWorldPoiCatalog{};
}
#endif
