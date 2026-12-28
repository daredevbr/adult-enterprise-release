#pragma once
#include <cstdint>

// VISE sdk/include/vise_natives.hpp @ 55d46f99. MIT, see third_party/vise/LICENSE.
namespace ae::game::ids {
inline constexpr std::uint64_t GET_ROOM_KEY_FROM_ENTITY = 0x14AD5039F891B91FULL;
inline constexpr std::uint64_t DISABLE_CONTROL_ACTION = 0xF863094301664992ULL;
inline constexpr std::uint64_t DOES_ANIM_DICT_EXIST = 0xF280EAF2AC80BB34ULL;
inline constexpr std::uint64_t GET_ENTITY_ANIM_CURRENT_TIME = 0x61D7758C9D8ADFC7ULL;
inline constexpr std::uint64_t GET_FRAME_COUNT = 0x030EFF3E882056A7ULL;
inline constexpr std::uint64_t GET_FRAME_TIME = 0xEB31C3C7A18DFDD6ULL;
inline constexpr std::uint64_t GET_GAME_TIMER = 0x582C0998B0981713ULL;
inline constexpr std::uint64_t _GET_PAUSE_STATE_FLAGS = 0x720E1FEEB8C2F549ULL;
inline constexpr std::uint64_t GET_PED_BONE_COORDS = 0xBF1794B1E83F8039ULL;
inline constexpr std::uint64_t HAS_ANIM_DICT_LOADED = 0xFF64BF35D8009017ULL;
inline constexpr std::uint64_t IS_CONTROL_PRESSED = 0x6A8DA5B50C5DE432ULL;
inline constexpr std::uint64_t IS_ENTITY_A_MISSION_ENTITY = 0xB24B442EEC7E6F09ULL;
inline constexpr std::uint64_t IS_ENTITY_PLAYING_ANIM = 0x593B6EB7211B62A3ULL;
inline constexpr std::uint64_t IS_ENTITY_VISIBLE = 0x805BFB3500369134ULL;
inline constexpr std::uint64_t IS_PED_USING_ANY_SCENARIO = 0x7F07AEBCA854B5CFULL;
inline constexpr std::uint64_t IS_PED_ON_FOOT = 0x4C80A64DFE011982ULL;
inline constexpr std::uint64_t IS_PED_GETTING_INTO_A_VEHICLE = 0xA8DDB87144F9D4D4ULL;
inline constexpr std::uint64_t IS_PED_RAGDOLL = 0xA7E3A4AAB81B1688ULL;
inline constexpr std::uint64_t IS_PED_SWIMMING = 0xED6A4B3D621CD89CULL;
inline constexpr std::uint64_t IS_PED_FLEEING = 0xC7E07B7D44331FF4ULL;
inline constexpr std::uint64_t IS_PED_IN_COMBAT = 0x9959D871B7A60E03ULL;
inline constexpr std::uint64_t IS_PED_CUFFED = 0x436EF97A8B1AA64CULL;
inline constexpr std::uint64_t IS_PED_FALLING = 0x0E3B205C046D5EFDULL;
inline constexpr std::uint64_t PLAY_ENTITY_SCRIPTED_ANIM = 0xB818030E885E113AULL;
inline constexpr std::uint64_t REMOVE_ANIM_DICT = 0xAC5CC2B9B89CEBAFULL;
inline constexpr std::uint64_t REQUEST_ANIM_DICT = 0xCDE06B4B579D5D52ULL;
inline constexpr std::uint64_t SET_ENTITY_COORDS_NO_OFFSET = 0x53E25C7ADC65CCAEULL;
inline constexpr std::uint64_t SET_ENTITY_NO_COLLISION_ENTITY = 0x7DDC3C721FC840F9ULL;
inline constexpr std::uint64_t SET_IK_TARGET = 0x903113263CD8863EULL;
inline constexpr std::uint64_t STOP_ANIM_TASK = 0x2BF15FF56800C95EULL;
// VISE 1.1.0 sdk/include/vise_natives.hpp (e447e6c).
inline constexpr std::uint64_t STOP_ENTITY_ANIM = 0x79216EA6879A6E26ULL;
inline constexpr std::uint64_t GET_ID_OF_THIS_THREAD = 0x9410969FAAADA3CBULL;
inline constexpr std::uint64_t _GET_GAME_TIMER_NON_SCALED_CLIPPED = 0xDEFC528DB7C473ABULL;
inline constexpr std::uint64_t _GET_PED_HEIGHT = 0x8DEE048BE2B6E330ULL;
inline constexpr std::uint64_t _IS_ENTITY_FROZEN = 0xA848BFF0F7C2B682ULL;
inline constexpr std::uint64_t _GET_PLAYER_CHARACTER_HASH = 0x6BB683FC651CCE47ULL;
inline constexpr std::uint64_t _GET_PARTNER_PLAYER_CHARACTER_HASH = 0xD619914E19AA62DDULL;
inline constexpr std::uint64_t _GET_PARTNER_PED = 0xDA47D31E9BE29968ULL;
// Live PersChar lookups, also verified against the VISE 0.9.8 SDK (3e5177ef).
inline constexpr std::uint64_t _QUERY_PERSCHAR_INDEX_FROM_HASH = 0xCFF4391AEED220A9ULL;
inline constexpr std::uint64_t _IS_PERSISTENT_CHARACTER_VALID = 0x6ECCAA0C7FF20C03ULL;
inline constexpr std::uint64_t _GET_PERSCHAR_PED_INDEX = 0x9351E011CE38F58EULL;
inline constexpr std::uint64_t _GET_PERSCHAR_INDEX_FROM_PED_INDEX = 0xC2AFEF69CD5E1C47ULL;
inline constexpr std::uint64_t _GET_PERSCHAR_INFO_HASH = 0xE14D40F7F7B2B95DULL;
inline constexpr std::uint64_t _GET_PERSCHAR_MODEL_NAME = 0x39FE8C2E5FF208F9ULL;
}
