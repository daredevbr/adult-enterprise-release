// SPDX-License-Identifier: GPL-3.0-only
// Adapted from charleskleinman/OStimGTA src/undress_metaped.h, v5.5.0
// 169461ba1d18dd847af510206cea39a13f55202b (2026-12-27).
// Shoe/sock distinction from 5.7.0 baf15f5ff29e3acd54bc816749d399c5bdd8aa69.
// AE retains the 5.5.0 underwear indices and its exact restoration receipts.
// Shared by the native adapter and table tests, without an engine dependency.
#pragma once
#include <cstdint>
#include <span>
namespace ostim::metaped_detail {
// ---- Clothing Category Groups (mapped from Skyrim OStim slots) ----
inline constexpr uint32_t kTorsoCats[] = {
    0xA997270Cu, 0x05028601u, 0xF8B760F6u, // bras
    0x96B79275u, 0xCD8BFF11u, 0x30D230E5u, // bodice
    0xB4489362u, 0xD274D9B8u, 0x9B85576Fu, // tapes
    0xB26E035Du, 0x156C4292u, 0x8BE5B104u, // lingerie
    0x1FA32872u, 0x12E116B2u, 0xDBF778A1u, // swimsuit
    0x1B3E549Cu, 0xD0C4E8D3u, 0xC4F25EB5u, // shirts
    0xB7174333u, 0x2530336Du, 0x1D36A415u, // tshirts
    0x3F50F104u, 0xCDC8E407u, 0xC18815D6u, // tanktops
    0x690FFEE0u, 0x2CAA4535u, 0x332E92D8u, // sweatshirts
    0x70D4BE6Au, 0x0818A780u, 0x7C3C43E7u, // hoodies
    0xB82D0DBAu, 0xAD664D61u, 0x53D302D9u, // jackets
    0xE06D30CEu, 0xECE2D351u, 0x9DEBFCC2u, // coats
    0x485EE834u, 0x52B16A2Eu, 0x995B4F19u, // vests
    0xAC641C9Au, 0x69BE105Fu, 0x58FED40Cu, // gilets
    0xE067789Fu, 0xF6DA9DB6u, 0x98647411u, // dress
    0x596DBAB8u, 0x9C8E8332u, 0xA5314752u, // costume
    0xF6D4976Du, 0xF9DC7A39u, 0xC97D976Au, // cycling
    0x76F0E272u, 0x35C97FE3u, 0x1D59E7C9u, // aprons
    0xF8BB65BEu, 0xD61925EEu, 0x67C09EC8u, // armortorso
    0x23858DCEu, 0xDF42DDF8u, 0x12805080u, // armorarm
};

inline constexpr uint32_t kLowerCats[] = {
    0x768BC00Au, 0x3E3E663Eu, 0xC78A7E1Bu, // undies
    0xB26E035Du, 0x156C4292u, 0x8BE5B104u, // lingerie
    0x1FA32872u, 0x12E116B2u, 0xDBF778A1u, // swimsuit
    0xE067789Fu, 0xF6DA9DB6u, 0x98647411u, // dress
    0x596DBAB8u, 0x9C8E8332u, 0xA5314752u, // costume
    0xF6D4976Du, 0xF9DC7A39u, 0xC97D976Au, // cycling
    0x76F0E272u, 0x35C97FE3u, 0x1D59E7C9u, // aprons
    0x1D4C528Au, 0xC9A23663u, 0xAED56539u, // pants
    0x917311A8u, 0x49C12CE0u, 0xF5D208E9u, // shorts
    0xA0E3AB7Fu, 0xDAB87ACEu, 0xFC364CF7u, // skirts
    0x8E88BCDEu, 0xF31023B4u, 0xD8814344u, // armorleg
};

inline constexpr uint32_t kFeetCats[] = {
    0xD7C6BADDu, 0xC694E875u, 0xF861E7CAu, // shoes
    0x777EC6EFu, 0x2393DFC8u, 0xABDEF141u, // boots
    0x7B420F92u, 0x0F8C1911u, 0x6034E61Eu, // socks
};
// The original aggregate remains the lookup for authored OStim slots 37/38.
inline constexpr auto kShoesCats=std::span{kFeetCats}.first<6>();
inline constexpr auto kSocksCats=std::span{kFeetCats}.last<3>();
static_assert(kShoesCats.size()+kSocksCats.size()==std::size(kFeetCats));

inline constexpr uint32_t kHandsCats[] = {
    0xEABE0032u, 0xBF41715Du, 0x8947A41Cu, // gloves
    0x23858DCEu, 0xDF42DDF8u, 0x12805080u, // armorarm
};

inline constexpr uint32_t kHeadgearCats[] = {
    0x9925C067u, 0x1D79B81Cu, 0xF9C3EB12u, // hats
    0x119F1244u, 0xFC12C26Eu, 0x6AA98185u, // helmets
    0x7505EF42u, 0xAD29236Eu, 0xD06BD5B2u, // masks
    0xD49A5421u, 0xBE054C73u, 0x1C1DD8CEu, // glasses
    0xAA762282u, 0x429C8851u, 0xC783FBDCu, // specs (prescription glasses)
};

// Holsters, belts, pouches, bags, straps & body gear (stripped on fullStrip / lower strip, restored on redress)
inline constexpr uint32_t kBodyGearCats[] = {
    0x7A4CDFC3u, 0xBD36AE49u, 0x3599A872u, 0xBCC9A791u, 0xC721C2ABu, 0x29972BF5u,
    0xCDD4AEB5u, 0x1B59D99Eu, 0x589AD0AEu, 0x83258230u, 0x515C25F5u, 0xD252B18Fu,
    0xB8F8D0AEu, 0x2406AF37u, 0x5519B61Au, 0x5FC29285u, 0xFE75E818u, 0xE55253E8u,
    0x284F1925u, 0xC9789984u, 0x357638EAu, 0x7939AA29u, 0x804BC50Du, 0x7B434C9Au,
    0xE42FA6F7u, 0x7FE84E9Eu, 0xFA35111Fu, 0x5B72184Au, 0x1B2AE76Cu, 0x0F334493u,
    0x4835F342u, 0x3F7F3587u, 0x35BC0933u, 0x3ABFC3EEu, 0xF833735Au, 0xF463F569u,
    0x3620668Eu, 0x5374A87Eu, 0x98C1C4CEu, 0xAE0CADF3u, 0x2BBA24D3u, 0x71C2EC23u,
    0x041E206Du, 0x877A2CF7u, 0x81332D8Cu, 0x507C807Du, 0x76F0E272u, 0x35C97FE3u,
    0x1D59E7C9u, 0x9BD332FBu, 0x2BEF17A5u, 0x3EFBF17Au, 0xE193801Eu, 0xF6C29CF8u,
    0x423D8367u, 0xECA1A362u, 0x95C392B3u, 0x813B3D06u, 0xA0D27180u, 0x874E227Fu,
    0x1C25FCFFu, 0x8D150D40u, 0xB699A081u, 0x5FA93914u, 0xB57E3AA1u, 0x9B20585Au,
    0x6A3525F3u, 0xBC87A0F7u, 0xF8F6EA7Du, 0xB6AA477Fu, 0x36F78B53u, 0x198C9A6Eu,
    0xBB96160Du, 0x1ED4D745u, 0x75060BEDu, 0x9899D996u, 0xA478703Eu, 0x6D7004FEu,
    0x3E433B5Fu, 0xEF9F3DC2u, 0x46B0D46Fu, 0x25EDE02Au, 0xBF718B3Au, 0xD2F55047u,
    0x398A31B5u,
    0xCB9390D3u, 0xB4D1B198u, 0x499877B7u, // beltattachments (fanny pack, waist gear)
    0x0BEFAAF4u, 0x2E012B8Eu, 0xD20D04A5u, // holsterswaist
    0x62835DE4u, 0xEA5195CAu, 0x53C9F582u, // armorloadout
    0xC612EE21u, 0xDBD1BC65u, 0x70D18ACEu, // anklets
};

// Stripped ONLY when base skin (bodyuppers 0x3817131D + bodylowers 0x44925BFD) is present!
inline constexpr uint32_t kSkinBackedFullCats[] = {
    0xAC82AD6Bu, 0x20AAFA4Du, 0x5E03C64Bu, // fullbody
};
inline constexpr uint32_t kSkinBackedUpperCats[] = {
    0x34596CE1u, 0xB094E700u, 0x05DCC7A8u, // basetops
};
inline constexpr uint32_t kSkinBackedLowerCats[] = {
    0x4E347DC1u, 0x6EDE472Eu, 0x121D2B2Bu, // basebottoms
};

// A one-piece garment belongs to only one menu entry. The order follows
// categoryToClothSlot in the referenced revision.
inline constexpr uint32_t kOuterUpperCats[] = {
    0x690FFEE0u, 0x2CAA4535u, 0x332E92D8u, // sweatshirts
    0x70D4BE6Au, 0x0818A780u, 0x7C3C43E7u, // hoodies
    0xB82D0DBAu, 0xAD664D61u, 0x53D302D9u, // jackets
    0xE06D30CEu, 0xECE2D351u, 0x9DEBFCC2u, // coats
    0x485EE834u, 0x52B16A2Eu, 0x995B4F19u, // vests
    0xAC641C9Au, 0x69BE105Fu, 0x58FED40Cu, // gilets
    0x76F0E272u, 0x35C97FE3u, 0x1D59E7C9u, // aprons
    0xF8BB65BEu, 0xD61925EEu, 0x67C09EC8u, // armortorso
    0x23858DCEu, 0xDF42DDF8u, 0x12805080u, // armorarm
};

// Stage 2 (Main upper): shirts, tshirts, tanktops, dresses, costumes, cycling
inline constexpr uint32_t kMidUpperCats[] = {
    0x1B3E549Cu, 0xD0C4E8D3u, 0xC4F25EB5u, // shirts
    0xB7174333u, 0x2530336Du, 0x1D36A415u, // tshirts
    0x3F50F104u, 0xCDC8E407u, 0xC18815D6u, // tanktops
    0xE067789Fu, 0xF6DA9DB6u, 0x98647411u, // dress
    0x596DBAB8u, 0x9C8E8332u, 0xA5314752u, // costume
    0xF6D4976Du, 0xF9DC7A39u, 0xC97D976Au, // cycling
};

// Stage 3 (Underwear upper): bras, bodice, tapes, lingerie, swimsuit
inline constexpr uint32_t kUnderUpperCats[] = {
    0xA997270Cu, 0x05028601u, 0xF8B760F6u, // bras
    0x96B79275u, 0xCD8BFF11u, 0x30D230E5u, // bodice
    0xB4489362u, 0xD274D9B8u, 0x9B85576Fu, // tapes
    0xB26E035Du, 0x156C4292u, 0x8BE5B104u, // lingerie
    0x1FA32872u, 0x12E116B2u, 0xDBF778A1u, // swimsuit
};

// Stage 2 (Main lower): pants, shorts, skirts, armorleg, dress, costume, cycling, aprons
inline constexpr uint32_t kMidLowerCats[] = {
    0x1D4C528Au, 0xC9A23663u, 0xAED56539u, // pants
    0x917311A8u, 0x49C12CE0u, 0xF5D208E9u, // shorts
    0xA0E3AB7Fu, 0xDAB87ACEu, 0xFC364CF7u, // skirts
    0x8E88BCDEu, 0xF31023B4u, 0xD8814344u, // armorleg
    0xE067789Fu, 0xF6DA9DB6u, 0x98647411u, // dress
    0x596DBAB8u, 0x9C8E8332u, 0xA5314752u, // costume
    0xF6D4976Du, 0xF9DC7A39u, 0xC97D976Au, // cycling
    0x76F0E272u, 0x35C97FE3u, 0x1D59E7C9u, // aprons
};

// Stage 3 (Underwear lower): undies, lingerie, swimsuit
inline constexpr uint32_t kUnderLowerCats[] = {
    0x768BC00Au, 0x3E3E663Eu, 0xC78A7E1Bu, // undies
    0xB26E035Du, 0x156C4292u, 0x8BE5B104u, // lingerie
    0x1FA32872u, 0x12E116B2u, 0xDBF778A1u, // swimsuit
};
template<class List>
constexpr bool ensembleContains(const List& cats,uint32_t cat) {
    for (auto key:cats) if (key==cat) return true;
    return false;
}
constexpr uint16_t ensembleCategory(uint32_t cat,bool bodySafe,bool skinBody) {
    if (ensembleContains(kHeadgearCats,cat)) return 1;
    if (ensembleContains(kOuterUpperCats,cat)) return bodySafe?2:0;
    if (ensembleContains(kHandsCats,cat)) return 4;
    if (ensembleContains(kBodyGearCats,cat)) return 8;
    if (ensembleContains(kShoesCats,cat)) return 64;
    if (ensembleContains(kSocksCats,cat)) return 512;
    if (skinBody) {
        if (ensembleContains(kSkinBackedUpperCats,cat) || ensembleContains(kSkinBackedFullCats,cat)) return 16;
        if (ensembleContains(kSkinBackedLowerCats,cat)) return 32;
    }
    if (!bodySafe) return 0;
    if (ensembleContains(kUnderUpperCats,cat)) return 128;
    if (ensembleContains(kUnderLowerCats,cat)) return 256;
    if (ensembleContains(kMidUpperCats,cat)) return 16;
    if (ensembleContains(kMidLowerCats,cat)) return 32;
    return 0;
}
} // namespace ostim::metaped_detail
