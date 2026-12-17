#pragma once
#include <array>
#include <cstdint>
#include <filesystem>
#include <memory>
#include <vector>

namespace Environment {
struct Obelisk {
    const wchar_t* name;
    int id;
    std::array<float,3> position;
    int first, count;
};

// Approximate search regions in world XY. Nearby puzzles can share a region.
// Centers are rounded to neighborhoods to avoid giving away viewpoints.
struct SearchArea {
    float x, y, radius;
};

struct Report {
    int id, face;
    const char* texture;
    SearchArea area;
};

// Game entity indices (portable IDs minus one). Order by face, then top to bottom.
inline constexpr Obelisk stones[] = {
    {L"사막", 0x00359, {-152.354f, 46.150f, 9.078f}, 0, 20},
    {L"채석장", 0x22073, {-31.185f, 80.642f, 9.424f}, 20, 14},
    {L"수도원", 0x00263, {29.366f, -65.761f, 16.384f}, 34, 20},
    {L"마을", 0x0A16C, {-72.691f, -39.955f, 1.540f}, 54, 30},
    {L"나무집", 0x00097, {84.592f, 156.351f, 13.985f}, 84, 23},
    {L"산비탈", 0x00367, {113.763f, -37.138f, 28.064f}, 107, 28}
};

inline constexpr Report reports[] = {
    // Desert
    {0x03367, 1, "symmetry_glass_up", {-190, 30, 24}},
    {0x0332B, 1, "symmetry_glass_down", {-190, 15, 24}},
    {0x28B8A, 1, "pot", {-185, -30, 20}},
    {0x037B6, 2, "windmill_b", {-100, 30, 32}},
    {0x037B2, 2, "windmill_a", {-100, 30, 32}},
    {0x000F7, 2, "windmill", {-100, 30, 32}},
    {0x3351D, 3, "sand", {-125, 60, 22}},
    {0x00771, 4, "spec_ruin", {-165, 165, 27}},
    {0x0053C, 4, "spec_ruin_2", {-165, 165, 27}},
    {0x335C8, 4, "spec_plaza_a", {-165, 165, 27}},
    {0x335C9, 4, "spec_plaza_b", {-165, 165, 27}},
    {0x337F8, 4, "water_level", {-180, 165, 20}},
    {0x037BB, 4, "lift_bottom", {-145, 125, 20}},
    {0x220E4, 4, "spec_wall_a", {-180, 210, 26}},
    {0x220E5, 4, "spec_wall_b", {-180, 210, 26}},
    {0x334B9, 5, "DesertShorelinePuzzle", {-240, 165, 25}},
    {0x334BC, 5, "DesertStaircasePuzzle", {-240, 165, 25}},
    {0x22106, 5, "spec_boat", {-255, 180, 35}},
    {0x0A14C, 5, "spec_reflect_lineup", {-180, 165, 20}},
    {0x0A14D, 5, "spec_reflect_lineup_b", {-180, 165, 20}},
    // Quarry
    {0x28A7B, 1, "quarry_d", {-15, 105, 20}},
    {0x005F6, 1, "stretched_line", {-15, 190, 25}},
    {0x00859, 1, "church", {-15, 190, 25}},
    {0x17CB9, 1, "tracks", {-65, 170, 22}},
    {0x28A4A, 1, "quarry_rock", {-55, 155, 25}},
    {0x334B6, 2, "dam", {-45, 80, 22}},
    {0x00614, 2, "elevator_crossing", {-65, 145, 24}},
    {0x28A4C, 2, "quarry_sand", {-65, 145, 24}},
    {0x0069D, 2, "askew", {-65, 145, 24}},
    {0x289CF, 3, "lake_dip", {-35, 75, 24}},
    {0x289D1, 3, "lake_dip_b", {-35, 75, 24}},
    {0x33692, 4, "bridge", {-40, -10, 23}},
    {0x03E77, 5, "field_a", {20, 55, 22}},
    {0x03E7C, 5, "field_b", {50, 60, 24}},
    // Monastery
    {0x03ABC, 1, "banyan_a", {50, -65, 23}},
    {0x03ABE, 1, "banyan_b", {50, -65, 23}},
    {0x03AC0, 1, "banyan_c", {55, -55, 23}},
    {0x03AC4, 1, "banyan_d", {50, -65, 23}},
    {0x03AC5, 2, "banyan_e", {55, -55, 23}},
    {0x03BE2, 3, "tile_occlusion", {35, -40, 20}},
    {0x03BE3, 3, "tile_occlusion_b", {35, -40, 20}},
    {0x0A409, 3, "from_above", {45, -15, 20}},
    {0x006E5, 4, "monastery_a", {10, -50, 23}},
    {0x006E6, 4, "monastery_b", {10, -50, 23}},
    {0x006E7, 4, "monastery_c", {10, -50, 23}},
    {0x034A7, 4, "monastery_side_a", {15, -35, 20}},
    {0x034AD, 4, "monastery_side_b", {15, -35, 20}},
    {0x034AF, 4, "monastery_side_c", {15, -35, 20}},
    {0x03DAB, 4, "monastery_d", {10, -50, 23}},
    {0x03DAC, 4, "monastery_e", {10, -50, 23}},
    {0x03DAD, 4, "monastery_f", {10, -50, 23}},
    {0x03E01, 5, "grassy_switchback", {30, -70, 20}},
    {0x289F4, 6, "forest_big", {15, -90, 22}},
    {0x289F5, 6, "forest_trail", {50, -75, 24}},
    // Town
    {0x035C7, 1, "hitch", {-150, -35, 20}},
    {0x01848, 2, "sconce", {-185, -160, 19}},
    {0x03D06, 2, "pool", {-155, -160, 22}},
    {0x33530, 2, "the_wall", {-145, -155, 22}},
    {0x33600, 2, "completion", {-155, -160, 22}},
    {0x28A2F, 2, "dock_stripe", {-90, -60, 32}},
    {0x28A37, 2, "dock_stripe_b", {-50, -90, 40}},
    {0x334A3, 2, "trail", {-130, -150, 25}},
    {0x3352F, 2, "sun", {-145, -155, 22}},
    {0x33857, 3, "starting_wall", {-90, -125, 40}},
    {0x33879, 3, "starting_wall_b", {-90, -125, 40}},
    {0x03C19, 3, "start_cliff_b", {-135, -185, 24}},
    {0x28B30, 4, "speed_run_water", {-25, -35, 19}},
    {0x035C9, 4, "hub_windows", {-25, -110, 27}},
    {0x038A6, 5, "tower_mid_b", {-40, -10, 21}},
    {0x038AA, 5, "tower_mid_c", {-40, -10, 21}},
    {0x03335, 5, "tower_mid", {-40, -10, 21}},
    {0x03412, 5, "tower_mid_a", {-40, -10, 21}},
    {0x03E3F, 5, "hub_lights_a", {-20, -5, 20}},
    {0x03E40, 5, "hub_lights_b", {-20, -5, 20}},
    {0x28B8E, 5, "platform", {-20, -5, 20}},
    {0x28B91, 6, "cloud2", {75, 5, 27}},
    {0x03BCE, 6, "hub_walls_a", {-40, -10, 21}},
    {0x03BCF, 6, "hub_walls_b", {-65, -35, 28}},
    {0x03BD1, 6, "hub_walls_c", {-65, 15, 24}},
    {0x339B6, 6, "moriarty", {-65, -5, 20}},
    {0x33A20, 6, "burke_c", {-65, -5, 20}},
    {0x33A29, 6, "burke_a", {-65, -5, 20}},
    {0x33A2A, 6, "burke_b", {-65, -5, 20}},
    {0x33B06, 6, "nostalghia", {-65, -5, 20}},
    // Treehouse
    {0x0053D, 1, "shadow_tree_1", {110, 110, 20}},
    {0x0053E, 1, "shadow_tree_2", {110, 110, 20}},
    {0x00769, 1, "shadow_tree_3", {125, 120, 24}},
    {0x33721, 2, "b_front", {175, 165, 34}},
    {0x220A7, 2, "tree_bridge_a", {120, 155, 20}},
    {0x220BD, 2, "tree_bridge_b", {115, 125, 24}},
    {0x03B22, 3, "three_over_a", {135, 210, 21}},
    {0x03B23, 3, "three_over_b", {135, 210, 21}},
    {0x03B24, 3, "three_over_c", {135, 210, 21}},
    {0x03B25, 3, "three_under", {135, 210, 25}},
    {0x03A79, 3, "ship_wrinkle", {180, 210, 22}},
    {0x28ABD, 3, "rope_inner", {180, 210, 22}},
    {0x28ABE, 3, "rope_outer", {180, 210, 22}},
    {0x3388F, 4, "metal", {75, 215, 24}},
    {0x28B29, 4, "ship_positive", {95, 225, 54}},
    {0x28B2A, 4, "ship_negative", {95, 225, 54}},
    {0x033BE, 5, "e_pressure_plates1", {55, 135, 24}},
    {0x033BF, 5, "e_pressure_plates2", {55, 135, 24}},
    {0x033DD, 5, "e_pressure_plates3", {55, 135, 24}},
    {0x018B6, 5, "e_pressure_plates4b", {55, 135, 24}},
    {0x033E5, 5, "e_pressure_plates4", {55, 135, 24}},
    {0x28AE9, 6, "keep_dirt", {55, 135, 24}},
    {0x3348F, 6, "mazes", {55, 135, 24}},
    // Mountainside
    {0x001A3, 1, "path", {155, -55, 22}},
    {0x335AE, 1, "cloud1", {130, -65, 25}},
    {0x000D3, 2, "flowers1", {165, -95, 20}},
    {0x035F5, 2, "colored_glass_door", {165, -95, 20}},
    {0x09D63, 2, "generated_force_bridge_a", {155, -55, 22}},
    {0x09D5E, 2, "generated_force_bridge_b1", {155, -55, 22}},
    {0x09D5D, 2, "generated_force_bridge_b2", {155, -55, 22}},
    {0x3370E, 3, "top2_a", {155, -55, 22}},
    {0x03601, 3, "flow_outward", {200, 10, 21}},
    {0x03603, 3, "flow_around", {200, 10, 21}},
    {0x03D0D, 3, "mountain1", {210, -95, 45}},
    {0x336C8, 3, "top_b", {155, -55, 22}},
    {0x33505, 3, "bush", {185, -50, 20}},
    {0x3369A, 3, "top_a", {155, -55, 22}},
    {0x035DE, 3, "flow_inward", {200, 10, 21}},
    {0x03A9E, 4, "marsh_b", {160, 15, 20}},
    {0x016B2, 4, "shapers_rotate", {160, 25, 22}},
    {0x3365F, 4, "b_rear", {210, 20, 24}},
    {0x03731, 4, "surface_angle", {200, 10, 21}},
    {0x036CE, 4, "shapers_rotate_b", {160, 25, 22}},
    {0x03C07, 4, "surprise", {185, -50, 20}},
    {0x03A93, 4, "marsh_a", {160, 15, 20}},
    {0x03AA6, 5, "marsh_c", {130, 45, 20}},
    {0x3397C, 5, "opening", {105, -35, 25}},
    {0x0A304, 5, "shapers_slide_b", {130, 45, 20}},
    {0x0105D, 5, "shapers_slide", {130, 45, 20}},
    {0x035CB, 6, "bamboo_a", {90, -75, 24}},
    {0x035CF, 6, "bamboo_b", {90, -75, 24}},
};

constexpr int total = int(std::size(reports));
static_assert(total == 135);
enum class Status : uint8_t { Unknown, Unsolved, Solved };
using Progress = std::array<Status, total>;
constexpr int iconSize = 128;
using Glyphs = std::array<std::vector<uint32_t>, total>;

struct State {
    Progress progress{};
    bool fromSave = false;
    std::shared_ptr<const Glyphs> glyphs;
    bool operator==(const State&) const = default;
};

std::shared_ptr<const Glyphs> LoadGlyphs(const std::filesystem::path& archive);
std::filesystem::path DefaultArchive();
bool ReadCampaign(const std::filesystem::path& path, Progress& result);
bool ReadLatest(Progress& result);
} // namespace Environment
