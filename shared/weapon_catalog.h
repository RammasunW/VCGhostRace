#pragma once

#include <cstdint>

namespace vcgr {

// Maps GTA Vice City eWeaponType (0..36, verified against reVC WeaponType.h & default.ide)
// plus virtual visual ID 37 for MI_MOBILE (258) during phone calls
// to the corresponding .dff / .txd base name in models\gta3.img. Returns nullptr for unarmed/non-mesh.
inline const char* WeaponAssetName(uint8_t weaponType) {
    switch (weaponType) {
        case 1:  return "brassknuckle";
        case 2:  return "screwdriver";
        case 3:  return "golfclub";
        case 4:  return "nitestick";
        case 5:  return "knifecur";
        case 6:  return "bat";
        case 7:  return "hammer";
        case 8:  return "cleaver";
        case 9:  return "machete";
        case 10: return "katana";
        case 11: return "chnsaw";
        case 12: return "grenade";
        case 14: return "teargas";
        case 15: return "molotov";
        case 16: return "missile";
        case 17: return "colt45";
        case 18: return "python";
        case 19: return "chromegun";
        case 20: return "shotgspa";
        case 21: return "buddyshot";
        case 22: return "tec9";
        case 23: return "uzi";
        case 24: return "ingramsl";
        case 25: return "mp5lng";
        case 26: return "m4";
        case 27: return "ruger";
        case 28: return "sniper";
        case 29: return "laser";
        case 30: return "rocketla";
        case 31: return "flame";
        case 32: return "m60";
        case 33: return "minigun";
        case 34: return "bomb";
        case 36: return "camera";
        case 37: return "cellphone"; // kWeaponVisualCellphone (MI_MOBILE = 258)
        default: return nullptr;
    }
}

} // namespace vcgr
