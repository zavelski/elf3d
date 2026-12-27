#pragma once
#include <array>
#include <cstdint>
#include <iosfwd>
#include <string_view>

namespace elf3d::viewer {
enum class BrowserFilter : std::uint8_t { all, shared, unused, cameras, lights, mesh_bearing };
enum class BrowserVisibilityFilter : std::uint8_t { all, visible, hidden };
enum class BrowserSort : std::uint8_t {
    source,
    name,
    triangles,
    vertices,
    instances,
    material,
    primitives,
    mesh
};
struct BrowserProjectionPreferences {
    std::array<char, 256> search{};
    BrowserFilter filter = BrowserFilter::all;
    BrowserVisibilityFilter visibility = BrowserVisibilityFilter::all;
    BrowserSort sort = BrowserSort::source;
    bool descending = false;
    std::uint32_t columns = 0;
    bool operator==(const BrowserProjectionPreferences&) const = default;
};
struct BrowserPresentationPreferences {
    std::array<BrowserProjectionPreferences, 3> projections;
    std::uint8_t active = 0; // Objects, Mesh Tree, Primitive List.
    bool operator==(const BrowserPresentationPreferences&) const = default;
};
struct DocumentBrowserState;
struct ViewerAssembly;
void synchronize_browser_preferences(ViewerAssembly& runtime);
[[nodiscard]] BrowserPresentationPreferences
capture_browser_preferences(const DocumentBrowserState& state);
void apply_browser_preferences(DocumentBrowserState& state,
                               const BrowserPresentationPreferences& preferences);
void write_browser_preferences(std::ostream& output,
                               const BrowserPresentationPreferences& preferences);
[[nodiscard]] bool read_browser_preference(BrowserPresentationPreferences& preferences,
                                           std::string_view line);
} // namespace elf3d::viewer
