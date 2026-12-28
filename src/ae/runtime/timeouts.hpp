#pragma once
#include <cstdint>

// Milliseconds of technical tolerance, not gameplay duration. A positive
// answer ends a wait immediately. Repeated queries do not restart the budget.
namespace ae::runtime::timeouts {
inline constexpr uint32_t launch=15000;
inline constexpr uint32_t bank=8500;
inline constexpr uint32_t firstClip=4000;
inline constexpr uint32_t missingClip=2000;
inline constexpr uint32_t missingPose=4500;
inline constexpr uint32_t wardrobeBatch=2000;
inline constexpr uint32_t wardrobe=3600;
inline constexpr uint32_t census=1200;
inline constexpr uint32_t arrivalPosition=2000;
inline constexpr uint32_t arrivalRoom=2000;
inline constexpr uint32_t returnBodies=6000;
inline constexpr uint32_t returnRoom=10000;
inline constexpr uint32_t returnPair=10500;
inline constexpr uint32_t gestureSample=3250;
inline constexpr uint32_t gestureExit=4500;
inline constexpr uint32_t page=3500;
inline constexpr uint32_t releasePhone=8000;
}
