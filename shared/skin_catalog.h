#pragma once

#include <cstdint>
#include <cstddef>

namespace vcgr {

struct SkinEntry {
    uint16_t id;        // Stable wire ID (default.ide ID for 1-7/9-106; >=200 reserved for named specials added in Phase 2)
    const char* asset;  // Model/TXD base name in gta3.img
    const char* label;  // Friendly display name
};

// Curated safe bipedal allowlist from E:\GTAVCjpcopy\data\default.ide.
// Explicitly excludes raw ID 0 (null placeholder) and missing gaps 8, 107, 108.
inline constexpr SkinEntry kSkinCatalog[] = {
    { 7,   "male01",  "Male 01 (7)" },
    { 1,   "cop",     "VCPD Cop (1)" },
    { 2,   "swat",    "SWAT (2)" },
    { 3,   "fbi",     "FBI (3)" },
    { 4,   "army",    "Army (4)" },
    { 5,   "medic",   "Medic (5)" },
    { 6,   "fireman", "Fireman (6)" },
    { 9,   "HFYST",   "HFYST (9)" },
    { 10,  "HFOST",   "HFOST (10)" },
    { 11,  "HMYST",   "HMYST (11)" },
    { 12,  "HMOST",   "HMOST (12)" },
    { 13,  "HFYRI",   "HFYRI (13)" },
    { 14,  "HFORI",   "HFORI (14)" },
    { 15,  "HMYRI",   "HMYRI (15)" },
    { 16,  "HMORI",   "HMORI (16)" },
    { 17,  "HFYBE",   "HFYBE (17)" },
    { 18,  "HFOBE",   "HFOBE (18)" },
    { 19,  "HMYBE",   "HMYBE (19)" },
    { 20,  "HMOBE",   "HMOBE (20)" },
    { 21,  "HFYBU",   "HFYBU (21)" },
    { 22,  "HFYMD",   "HFYMD (22)" },
    { 23,  "HFYCG",   "HFYCG (23)" },
    { 24,  "HFYPR",   "HFYPR (24)" },
    { 25,  "HFOTR",   "HFOTR (25)" },
    { 26,  "HMOTR",   "HMOTR (26)" },
    { 27,  "HMYAP",   "HMYAP (27)" },
    { 28,  "HMOCA",   "HMOCA (28)" },
    { 29,  "BMODK",   "BMODK (29)" },
    { 30,  "BMYCR",   "BMYCR (30)" },
    { 31,  "BFYST",   "BFYST (31)" },
    { 32,  "BFOST",   "BFOST (32)" },
    { 33,  "BMYST",   "BMYST (33)" },
    { 34,  "BMOST",   "BMOST (34)" },
    { 35,  "BFYRI",   "BFYRI (35)" },
    { 36,  "BFORI",   "BFORI (36)" },
    { 37,  "BMYRI",   "BMYRI (37)" },
    { 38,  "BFYBE",   "BFYBE (38)" },
    { 39,  "BMYBE",   "BMYBE (39)" },
    { 40,  "BFOBE",   "BFOBE (40)" },
    { 41,  "BMOBE",   "BMOBE (41)" },
    { 42,  "BMYBU",   "BMYBU (42)" },
    { 43,  "BFYPR",   "BFYPR (43)" },
    { 44,  "BFOTR",   "BFOTR (44)" },
    { 45,  "BMOTR",   "BMOTR (45)" },
    { 46,  "BMYPI",   "BMYPI (46)" },
    { 47,  "BMYBB",   "BMYBB (47)" },
    { 48,  "WMYCR",   "WMYCR (48)" },
    { 49,  "WFYST",   "WFYST (49)" },
    { 50,  "WFOST",   "WFOST (50)" },
    { 51,  "WMYST",   "WMYST (51)" },
    { 52,  "WMOST",   "WMOST (52)" },
    { 53,  "WFYRI",   "WFYRI (53)" },
    { 54,  "WFORI",   "WFORI (54)" },
    { 55,  "WMYRI",   "WMYRI (55)" },
    { 56,  "WMORI",   "WMORI (56)" },
    { 57,  "WFYBE",   "WFYBE (57)" },
    { 58,  "WMYBE",   "WMYBE (58)" },
    { 59,  "WFOBE",   "WFOBE (59)" },
    { 60,  "WMOBE",   "WMOBE (60)" },
    { 61,  "WMYCW",   "WMYCW (61)" },
    { 62,  "WMYGO",   "WMYGO (62)" },
    { 63,  "WFOGO",   "WFOGO (63)" },
    { 64,  "WMOGO",   "WMOGO (64)" },
    { 65,  "WFYLG",   "WFYLG (65)" },
    { 66,  "WMYLG",   "WMYLG (66)" },
    { 67,  "WFYBU",   "WFYBU (67)" },
    { 68,  "WMYBU",   "WMYBU (68)" },
    { 69,  "WMOBU",   "WMOBU (69)" },
    { 70,  "WFYPR",   "WFYPR (70)" },
    { 71,  "WFOTR",   "WFOTR (71)" },
    { 72,  "WMOTR",   "WMOTR (72)" },
    { 73,  "WMYPI",   "WMYPI (73)" },
    { 74,  "WMOCA",   "WMOCA (74)" },
    { 75,  "WFYJG",   "WFYJG (75)" },
    { 76,  "WMYJG",   "WMYJG (76)" },
    { 77,  "WFYSK",   "WFYSK (77)" },
    { 78,  "WMYSK",   "WMYSK (78)" },
    { 79,  "WFYSH",   "WFYSH (79)" },
    { 80,  "WFOSH",   "WFOSH (80)" },
    { 81,  "JFOTO",   "JFOTO (81)" },
    { 82,  "JMOTO",   "JMOTO (82)" },
    { 83,  "CBa",     "Cuban A (83)" },
    { 84,  "CBb",     "Cuban B (84)" },
    { 85,  "HNa",     "Haitian A (85)" },
    { 86,  "HNb",     "Haitian B (86)" },
    { 87,  "SGa",     "Streetwannabe A (87)" },
    { 88,  "SGb",     "Streetwannabe B (88)" },
    { 89,  "CLa",     "Coke A (89)" },
    { 90,  "CLb",     "Coke B (90)" },
    { 91,  "GDa",     "Security A (91)" },
    { 92,  "GDb",     "Security B (92)" },
    { 93,  "BKa",     "Biker A (93)" },
    { 94,  "BKb",     "Biker B (94)" },
    { 95,  "PGa",     "PGa (95)" },
    { 96,  "PGb",     "PGb (96)" },
    { 97,  "vice1",   "Vice Squad 1 (97)" },
    { 98,  "vice2",   "Vice Squad 2 (98)" },
    { 99,  "vice3",   "Vice Squad 3 (99)" },
    { 100, "vice4",   "Vice Squad 4 (100)" },
    { 101, "vice5",   "Vice Squad 5 (101)" },
    { 102, "vice6",   "Vice Squad 6 (102)" },
    { 103, "vice7",   "Vice Squad 7 (103)" },
    { 104, "vice8",   "Vice Squad 8 (104)" },
    { 105, "WFYG1",   "WFYG1 (105)" },
    { 106, "WFYG2",   "WFYG2 (106)" },
    // Player outfits & special characters verified directly in models\gta3.dir.
    { 200, "player",  "Tommy - Street (player)" },
    { 201, "player2", "Tommy - Soiree (player2)" },
    { 202, "player3", "Tommy - Coveralls (player3)" },
    { 203, "player4", "Tommy - Country Club (player4)" },
    { 204, "player5", "Tommy - Havana (player5)" },
    { 205, "player6", "Tommy - Cop (player6)" },
    { 206, "player7", "Tommy - Casual (player7)" },
    { 207, "player8", "Tommy - Tracksuit (player8)" },
    { 208, "player9", "Tommy - Mr. Vercetti (player9)" },
    { 209, "play10",  "Tommy - Bank Job (play10)" },
    { 210, "play11",  "Tommy - Frankie (play11)" },
    { 211, "play12",  "Tommy - Red Track (play12)" },
    { 212, "igbuddy", "Lance Vance (igbuddy)" },
    { 213, "igbudy2", "Lance - Suit (igbudy2)" },
    { 214, "igbudy3", "Lance - Variant (igbudy3)" },
    { 215, "igcandy", "Candy Suxxx (igcandy)" },
    { 216, "igcolon", "Col. Cortez (igcolon)" },
    { 217, "igdiaz",  "Ricardo Diaz (igdiaz)" },
    { 218, "igdick",  "Dick (igdick)" },
    { 219, "iggonz",  "Gonzalez (iggonz)" },
    { 220, "ighlary", "Hilary (ighlary)" },
    { 221, "ighlry2", "Hilary - Heist (ighlry2)" },
    { 222, "igjezz",  "Jezz Torrent (igjezz)" },
    { 223, "igken",   "Ken Rosenberg (igken)" },
    { 224, "igmerc",  "Mercedes (igmerc)" },
    { 225, "igmerc2", "Mercedes - Party (igmerc2)" },
    { 226, "igmike",  "Mike (igmike)" },
    { 227, "igmike2", "Mike - Variant (igmike2)" },
    { 228, "igpercy", "Percy (igpercy)" },
    { 229, "igphil",  "Phil Cassidy (igphil)" },
    { 230, "igphil2", "Phil - Variant (igphil2)" },
    { 231, "igphil3", "Phil - One-Arm (igphil3)" },
    { 232, "igsonny", "Sonny Forelli (igsonny)" },
    { 233, "igalscb", "Alvarez (igalscb)" },
};

inline constexpr size_t kSkinCatalogCount = sizeof(kSkinCatalog) / sizeof(kSkinCatalog[0]);
inline constexpr uint16_t kDefaultSkinId = 7; // male01

inline const SkinEntry* FindSkinById(uint16_t id) {
    for (size_t i = 0; i < kSkinCatalogCount; ++i) {
        if (kSkinCatalog[i].id == id)
            return &kSkinCatalog[i];
    }
    return nullptr;
}

inline size_t FindSkinIndex(uint16_t id) {
    for (size_t i = 0; i < kSkinCatalogCount; ++i) {
        if (kSkinCatalog[i].id == id)
            return i;
    }
    return 0;
}

inline uint16_t SanitizeSkinId(uint16_t id) {
    return FindSkinById(id) ? id : kDefaultSkinId;
}

} // namespace vcgr
