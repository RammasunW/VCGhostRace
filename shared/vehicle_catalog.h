#pragma once

#include <cstdint>

namespace vcgr {

enum class VehicleKind : uint8_t {
    Car = 0,
    Boat = 1,
    Heli = 2,
    Plane = 3,
    Bike = 4,
    RealHeli = 5, // Player-flyable helicopters (type=car in default.ide, HANDLING_IS_HELI)
};

struct VehicleEntry {
    uint16_t modelId;
    const char* asset; // Base name for <asset>.dff and <asset>.txd in models\gta3.img
    VehicleKind kind;
    int16_t wheelId;   // -1 = no added wheel atomic
    float wheelScale;
    bool hideDriver;
};

// Complete table of GTA Vice City vehicle models 130..236 (from E:\GTAVCjpcopy\data\default.ide).
inline constexpr VehicleEntry kVehicleCatalog[] = {
    { 130, "landstal", VehicleKind::Car, 254, 0.800f, false },
    { 131, "idaho", VehicleKind::Car, 256, 0.640f, false },
    { 132, "stinger", VehicleKind::Car, 250, 0.700f, false },
    { 133, "linerun", VehicleKind::Car, 255, 1.100f, false },
    { 134, "peren", VehicleKind::Car, 253, 0.660f, false },
    { 135, "sentinel", VehicleKind::Car, 254, 0.700f, false },
    { 136, "rio", VehicleKind::Boat,  -1, 1.000f, false },
    { 137, "firetruk", VehicleKind::Car, 255, 1.000f, false },
    { 138, "trash", VehicleKind::Car, 255, 1.060f, false },
    { 139, "stretch", VehicleKind::Car, 251, 0.750f, false },
    { 140, "manana", VehicleKind::Car, 256, 0.700f, false },
    { 141, "infernus", VehicleKind::Car, 237, 0.740f, false },
    { 142, "voodoo", VehicleKind::Car, 253, 0.700f, false },
    { 143, "pony", VehicleKind::Car, 252, 0.700f, false },
    { 144, "mule", VehicleKind::Car, 239, 0.760f, false },
    { 145, "cheetah", VehicleKind::Car, 250, 0.700f, false },
    { 146, "ambulan", VehicleKind::Car, 252, 0.900f, false },
    { 147, "fbicar", VehicleKind::Car, 251, 0.700f, false },
    { 148, "moonbeam", VehicleKind::Car, 252, 0.700f, false },
    { 149, "esperant", VehicleKind::Car, 253, 0.640f, false },
    { 150, "taxi", VehicleKind::Car, 251, 0.700f, false },
    { 151, "washing", VehicleKind::Car, 251, 0.700f, false },
    { 152, "bobcat", VehicleKind::Car, 254, 0.700f, false },
    { 153, "mrwhoop", VehicleKind::Car, 239, 0.700f, false },
    { 154, "bfinject", VehicleKind::Car, 238, 0.900f, false },
    { 155, "hunter", VehicleKind::RealHeli,  -1, 0.640f, false },
    { 156, "police", VehicleKind::Car, 251, 0.700f, false },
    { 157, "enforcer", VehicleKind::Car, 255, 0.900f, false },
    { 158, "securica", VehicleKind::Car, 255, 0.850f, false },
    { 159, "banshee", VehicleKind::Car, 237, 0.700f, false },
    { 160, "predator", VehicleKind::Boat,  -1, 1.000f, false },
    { 161, "bus", VehicleKind::Car, 255, 0.900f, false },
    { 162, "rhino", VehicleKind::Car, 255, 1.500f, true },
    { 163, "barracks", VehicleKind::Car, 255, 1.200f, false },
    { 164, "cuban", VehicleKind::Car, 253, 0.700f, false },
    { 165, "chopper", VehicleKind::Heli,  -1, 1.000f, true },
    { 166, "angel", VehicleKind::Bike,  23, 0.654f, false },
    { 167, "coach", VehicleKind::Car, 255, 1.000f, false },
    { 168, "cabbie", VehicleKind::Car, 253, 0.700f, false },
    { 169, "stallion", VehicleKind::Car, 253, 0.700f, false },
    { 170, "rumpo", VehicleKind::Car, 252, 0.700f, false },
    { 171, "rcbandit", VehicleKind::Car, 250, 0.250f, true },
    { 172, "romero", VehicleKind::Car, 253, 0.660f, false },
    { 173, "packer", VehicleKind::Car, 255, 1.100f, false },
    { 174, "sentxs", VehicleKind::Car, 254, 0.700f, false },
    { 175, "admiral", VehicleKind::Car, 254, 0.680f, false },
    { 176, "squalo", VehicleKind::Boat,  -1, 1.000f, false },
    { 177, "seaspar", VehicleKind::RealHeli,  -1, 0.700f, false },
    { 178, "pizzaboy", VehicleKind::Bike,  16, 0.464f, false },
    { 179, "gangbur", VehicleKind::Car, 252, 0.780f, false },
    { 180, "airtrain", VehicleKind::Plane,  -1, 1.000f, true },
    { 181, "deaddodo", VehicleKind::Plane,  -1, 1.000f, true },
    { 182, "speeder", VehicleKind::Boat,  -1, 1.000f, false },
    { 183, "reefer", VehicleKind::Boat,  -1, 1.000f, false },
    { 184, "tropic", VehicleKind::Boat,  -1, 1.000f, false },
    { 185, "flatbed", VehicleKind::Car, 255, 1.200f, false },
    { 186, "yankee", VehicleKind::Car, 255, 0.840f, false },
    { 187, "caddy", VehicleKind::Car, 251, 0.500f, false },
    { 188, "zebra", VehicleKind::Car, 253, 0.750f, false },
    { 189, "topfun", VehicleKind::Car, 252, 0.700f, false },
    { 190, "skimmer", VehicleKind::Boat,  -1, 1.000f, false },
    { 191, "pcj600", VehicleKind::Bike,  16, 0.670f, false },
    { 192, "faggio", VehicleKind::Bike,  16, 0.464f, false },
    { 193, "freeway", VehicleKind::Bike,  23, 0.654f, false },
    { 194, "rcbaron", VehicleKind::Car, 250, 0.250f, true },
    { 195, "rcraider", VehicleKind::RealHeli,  -1, 0.250f, true },
    { 196, "glendale", VehicleKind::Car, 253, 0.700f, false },
    { 197, "oceanic", VehicleKind::Car, 253, 0.700f, false },
    { 198, "sanchez", VehicleKind::Bike,  23, 0.660f, false },
    { 199, "sparrow", VehicleKind::RealHeli,  -1, 0.700f, false },
    { 200, "patriot", VehicleKind::Car, 238, 0.900f, false },
    { 201, "lovefist", VehicleKind::Car, 251, 0.750f, false },
    { 202, "coastg", VehicleKind::Boat,  -1, 1.000f, false },
    { 203, "dinghy", VehicleKind::Boat,  -1, 1.000f, false },
    { 204, "hermes", VehicleKind::Car, 253, 0.700f, false },
    { 205, "sabre", VehicleKind::Car, 253, 0.700f, false },
    { 206, "sabretur", VehicleKind::Car, 253, 0.700f, false },
    { 207, "pheonix", VehicleKind::Car, 250, 0.740f, false },
    { 208, "walton", VehicleKind::Car, 254, 0.700f, false },
    { 209, "regina", VehicleKind::Car, 251, 0.700f, false },
    { 210, "comet", VehicleKind::Car, 250, 0.700f, false },
    { 211, "deluxo", VehicleKind::Car, 237, 0.700f, false },
    { 212, "burrito", VehicleKind::Car, 239, 0.700f, false },
    { 213, "spand", VehicleKind::Car, 255, 0.760f, false },
    { 214, "marquis", VehicleKind::Boat,  -1, 1.000f, false },
    { 215, "baggage", VehicleKind::Car, 252, 0.600f, false },
    { 216, "kaufman", VehicleKind::Car, 253, 0.700f, false },
    { 217, "maverick", VehicleKind::RealHeli,  -1, 0.700f, false },
    { 218, "vcnmav", VehicleKind::RealHeli,  -1, 0.700f, false },
    { 219, "rancher", VehicleKind::Car, 238, 0.930f, false },
    { 220, "fbiranch", VehicleKind::Car, 254, 0.950f, false },
    { 221, "virgo", VehicleKind::Car, 251, 0.700f, false },
    { 222, "greenwoo", VehicleKind::Car, 251, 0.700f, false },
    { 223, "jetmax", VehicleKind::Boat,  -1, 1.000f, false },
    { 224, "hotring", VehicleKind::Car, 254, 0.820f, false },
    { 225, "sandking", VehicleKind::Car, 238, 1.050f, false },
    { 226, "blistac", VehicleKind::Car, 254, 0.700f, false },
    { 227, "polmav", VehicleKind::RealHeli,  -1, 0.700f, false },
    { 228, "boxville", VehicleKind::Car, 255, 0.760f, false },
    { 229, "benson", VehicleKind::Car, 239, 0.760f, false },
    { 230, "mesa", VehicleKind::Car, 254, 0.800f, false },
    { 231, "rcgoblin", VehicleKind::RealHeli,  -1, 0.250f, true },
    { 232, "hotrina", VehicleKind::Car, 254, 0.820f, false },
    { 233, "hotrinb", VehicleKind::Car, 254, 0.820f, false },
    { 234, "bloodra", VehicleKind::Car, 256, 0.700f, false },
    { 235, "bloodrb", VehicleKind::Car, 253, 0.700f, false },
    { 236, "vicechee", VehicleKind::Car, 250, 0.700f, false },
};

inline const VehicleEntry* FindVehicleById(uint16_t modelId) {
    if (modelId < 130u || modelId > 236u)
        return nullptr;
    return &kVehicleCatalog[modelId - 130u];
}

// Maps default.ide car wheel model IDs to the high-LOD frame name inside models\generic\wheels.DFF.
inline const char* WheelFrameNameL0(int16_t wheelId) {
    switch (wheelId) {
        case 237: return "wheel_rim_l0";
        case 238: return "wheel_offroad_l0";
        case 239: return "wheel_truck_l0";
        case 250: return "wheel_sport_l0";
        case 251: return "wheel_saloon_l0";
        case 252: return "wheel_lightvan_l0";
        case 253: return "wheel_classic_l0";
        case 254: return "wheel_alloy_l0";
        case 255: return "wheel_lighttruck_l0";
        case 256: return "wheel_smallcar_l0";
        default:  return nullptr;
    }
}

struct SirenVisualDef {
    float x1, y1, z1;
    float x2, y2, z2;
    uint8_t r1, g1, b1;
    uint8_t r2, g2, b2;
    bool dualBar;
};

// Matches re3-miami Automobile.cpp:2071-2205.
inline bool GetVehicleSirenDef(uint16_t modelId, SirenVisualDef& out) {
    switch (modelId) {
        case 137: // firetruk
            out = { 1.1f, 1.7f, 2.0f, -1.1f, 1.7f, 2.0f, 255, 40, 40, 255, 220, 40, true };
            return true;
        case 146: // ambulan
            out = { 1.1f, 0.9f, 1.6f, -1.1f, 0.9f, 1.6f, 255, 40, 40, 255, 255, 255, true };
            return true;
        case 156: // police
            out = { 0.7f, -0.4f, 1.0f, -0.7f, -0.4f, 1.0f, 255, 40, 40, 50, 120, 255, true };
            return true;
        case 157: // enforcer
            out = { 1.1f, 0.8f, 1.2f, -1.1f, 0.8f, 1.2f, 255, 40, 40, 50, 120, 255, true };
            return true;
        case 220: // fbiranch
            out = { 0.4f, 0.6f, 0.3f, 0.4f, 0.6f, 0.3f, 50, 120, 255, 50, 120, 255, false };
            return true;
        case 236: // vicechee
            out = { 0.4f, 0.6f, 0.3f, 0.4f, 0.6f, 0.3f, 255, 70, 70, 255, 70, 70, false };
            return true;
        default:
            return false;
    }
}

// panelDamageFlags layout inside StateVehiclePacket (zero wire-size change).
// Bits 0..6: panels damaged (wing_lf, wing_rf, wing_lr, wing_rr, windscreen, bump_front, bump_rear)
// Bits 8..13: doors damaged (bonnet, boot, door_lf, door_rf, door_lr, door_rr)
// StateVehiclePacket::reserved used as missingMask:
// Bits 0..5: doors missing (bonnet, boot, door_lf, door_rf, door_lr, door_rr)
// Bit 6: front bumper missing, Bit 7: rear bumper missing.

} // namespace vcgr
