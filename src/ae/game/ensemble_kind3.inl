// SPDX-License-Identifier: GPL-3.0-only
// Adapted from charleskleinman/OStimGTA src/undress_metaped.h, v5.5.0
// 169461ba1d18dd847af510206cea39a13f55202b (2026-12-27).
// Included inside ostim::metaped_detail. Only an exact 1.0.2.1 host is
// eligible. No address scans or alternate signatures for this request path.
// ---- GTA VI 1.0.2.1 Kind-3 Composed Outfit Request RVAs (verified from 0x03850C10) ----
// Story/wardrobe/save outfits (e.g. Lucia in Chapter 2) are stored as Kind-3 composed layers.
// Direct RemoveCategories leaves the Kind-3 piece list intact, so any rebuild re-equips the outfit.
inline constexpr uint64_t kHasKind3Rva      = 0x00ABF950ull;  // HasKind3Layer(CMetaPed*) -> uint8_t
inline constexpr uint64_t kPedGenderCompRva = 0x04E59150ull;  // GetPedGenderComp(uint32_t ecs) -> void* (gender byte +0x2A)
inline constexpr uint64_t kReqAllocRva      = 0x01AD8D40ull;  // ReqAlloc(uint32_t* handleOut, uint8_t* reusedOut, uint8_t genderByte)
inline constexpr uint64_t kReqInitRva       = 0x01AAB2B0ull;  // ReqInit(uint32_t reqHandle)
inline constexpr uint64_t kReqAttachRva     = 0x01AD8A60ull;  // ReqAttach(CPed*, uint32_t reqHandle)
inline constexpr uint64_t kReqRemoveRva     = 0x02777040ull;  // ReqRemove(uint32_t itemHash, uint32_t reqHandle) -> uint8_t
inline constexpr uint64_t kReqAddRva        = 0x01D8E120ull;  // ReqAdd(const uint32_t pair[2], uint32_t reqHandle, uint32_t, uint32_t) -> uint8_t
inline constexpr uint64_t kReqSubmitRva     = 0x027993D0ull;  // ReqSubmit(uint32_t reqHandle, uint8_t apply, const Delegate*, const Delegate*) -> uint8_t
inline constexpr uint64_t kReqReleaseRva    = 0x027724C0ull;  // ReqRelease(uint32_t reqHandle)
inline constexpr uint64_t kReqOnCompleteRva = 0x02799230ull;  // Engine onComplete delegate invoke ({pedPoolHandle, reqHandle})
inline constexpr uint64_t kReqOnFailRva     = 0x02799220ull;  // Engine onFail delegate invoke ({reqHandle})
inline constexpr uint64_t kReqCopy4Rva      = 0x013B41F0ull;  // Engine delegate copy4
inline constexpr uint64_t kReqCopy8Rva      = 0x0236C450ull;  // Engine delegate copy8
inline constexpr uint64_t kReqDestroyRva    = 0x00004380ull;  // Engine delegate no-op destroy
inline constexpr uint64_t kPedPoolPtrRva    = 0x0ABB6918ull;  // Global CPed pool pointer (used by 0x03850C10 / 0x02799230)

inline constexpr uint8_t kHasKind3Sig[]      = {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x47, 0x80, 0xB0, 0xFF, 0x8B, 0x50, 0x04};
inline constexpr uint8_t kPedGenderCompSig[] = {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00};
inline constexpr uint8_t kReqAllocSig[]      = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE, 0x48, 0x8D};
inline constexpr uint8_t kReqInitSig[]       = {0x56, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xCE, 0x48, 0x8D, 0x0D, 0xFA, 0xA7};
inline constexpr uint8_t kReqAttachSig[]     = {0x41, 0xB0, 0x02, 0xE9, 0xA8, 0x03, 0x00, 0x00};
inline constexpr uint8_t kReqRemoveSig[]     = {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x89, 0xCE, 0x48, 0x8D, 0x0D};
inline constexpr uint8_t kReqAddSig[]        = {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53};
inline constexpr uint8_t kReqSubmitSig[]     = {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00};
inline constexpr uint8_t kReqReleaseSig[]    = {0x56, 0x48, 0x83, 0xEC, 0x30, 0x89, 0xCE, 0x48, 0x8D, 0x0D, 0xEA, 0x35};
inline constexpr uint8_t kReqOnCompleteSig[] = {0x56, 0x48, 0x83, 0xEC, 0x60, 0x8B, 0x01, 0x48, 0x3D, 0xFF, 0xFF, 0x01};
inline constexpr uint8_t kReqOnFailSig[]     = {0x8B, 0x09, 0xE9, 0x99, 0x92, 0xFD, 0xFF};
inline constexpr uint8_t kReqCopy4Sig[]      = {0x48, 0x85, 0xC9, 0x74, 0x04, 0x8B, 0x02, 0x89, 0x01, 0xC3};
inline constexpr uint8_t kReqCopy8Sig[]      = {0x48, 0x85, 0xC9, 0x74, 0x0A, 0x8B, 0x02, 0x89, 0x01, 0x8B, 0x42, 0x04};
inline constexpr uint8_t kReqDestroySig[]    = {0xC3};

using HasKind3Fn      = uint8_t(__fastcall*)(uint64_t);
using PedGenderCompFn = uint64_t(__fastcall*)(uint32_t);
using ReqAllocFn      = void(__fastcall*)(uint32_t*, uint8_t*, uint8_t);
using ReqInitFn       = void(__fastcall*)(uint32_t);
using ReqAttachFn     = void(__fastcall*)(uint64_t, uint32_t);
using ReqRemoveFn     = uint8_t(__fastcall*)(uint32_t, uint32_t);
using ReqAddFn        = uint8_t(__fastcall*)(const uint32_t*, uint32_t, uint32_t, uint32_t);
using ReqSubmitFn     = uint8_t(__fastcall*)(uint32_t, uint8_t, const Delegate*, const Delegate*);
using ReqReleaseFn    = void(__fastcall*)(uint32_t);
struct ItemPackPair { uint32_t item,pack; };
inline bool g_canKind3Req{};

inline bool kind3Supported() {
    return
                      same(kHasKind3Rva, kHasKind3Sig, sizeof(kHasKind3Sig)) &&
                      same(kPedGenderCompRva, kPedGenderCompSig, sizeof(kPedGenderCompSig)) &&
                      same(kReqAllocRva, kReqAllocSig, sizeof(kReqAllocSig)) &&
                      same(kReqInitRva, kReqInitSig, sizeof(kReqInitSig)) &&
                      same(kReqAttachRva, kReqAttachSig, sizeof(kReqAttachSig)) &&
                      same(kReqRemoveRva, kReqRemoveSig, sizeof(kReqRemoveSig)) &&
                      same(kReqAddRva, kReqAddSig, sizeof(kReqAddSig)) &&
                      same(kReqSubmitRva, kReqSubmitSig, sizeof(kReqSubmitSig)) &&
                      same(kReqReleaseRva, kReqReleaseSig, sizeof(kReqReleaseSig)) &&
                      same(kReqOnCompleteRva, kReqOnCompleteSig, sizeof(kReqOnCompleteSig)) &&
                      same(kReqOnFailRva, kReqOnFailSig, sizeof(kReqOnFailSig)) &&
                      same(kReqCopy4Rva, kReqCopy4Sig, sizeof(kReqCopy4Sig)) &&
                      same(kReqCopy8Rva, kReqCopy8Sig, sizeof(kReqCopy8Sig)) &&
                      same(kReqDestroyRva, kReqDestroySig, sizeof(kReqDestroySig)) &&
                      readable(g_base + kPedPoolPtrRva, 8);
}

// Pure-C SEH wrappers for GTA VI Kind-3 composed outfit batch requests (ZERO C++ destructors inside __try).
__declspec(noinline) inline int guardedHasKind3Seh(uint64_t meta) {
    if (!g_canKind3Req || !meta) return 0;
    __try {
        return reinterpret_cast<HasKind3Fn>(g_base + kHasKind3Rva)(meta) ? 1 : 0;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}

__declspec(noinline) inline int guardedKind3BatchSeh(uint64_t cped, uint32_t ecs,
                                                     const uint32_t* removeItems, uint32_t removeCount,
                                                     const ItemPackPair* addPairs, uint32_t addCount) {
    if (!g_canKind3Req || !cped || !ecs) return 0;
    if ((!removeItems || removeCount == 0) && (!addPairs || addCount == 0)) return 0;
    __try {
        // Compute pedPoolHandle matching 0x03850D86..0x03850DFE
        const uint64_t poolPtr = *reinterpret_cast<const uint64_t*>(g_base + kPedPoolPtrRva);
        if (!poolPtr || !readable(poolPtr, 0x30)) return 0;
        const uint64_t poolBase = *reinterpret_cast<const uint64_t*>(poolPtr + 0x00);
        const uint32_t stride   = *reinterpret_cast<const uint32_t*>(poolPtr + 0x08);
        const uint64_t flagsArr = *reinterpret_cast<const uint64_t*>(poolPtr + 0x28);
        if (!poolBase || !stride || !flagsArr || cped < poolBase) return 0;
        const uint64_t diff = cped - poolBase;
        if ((diff % stride) != 0) return 0;
        if (diff / stride >= 0x1FFFFu) return 0;
        const uint32_t idx = static_cast<uint32_t>(diff / stride);
        if (idx >= 0x1FFFFu || !readable(flagsArr + uint64_t(idx) * 4u, 4)) return 0;
        const uint32_t gen = *reinterpret_cast<const uint32_t*>(flagsArr + uint64_t(idx) * 4u) & 0xFFFE0000u;
        const uint32_t pedPoolHandle = gen | (idx & 0x1FFFFu);

        const uint64_t gcomp = reinterpret_cast<PedGenderCompFn>(g_base + kPedGenderCompRva)(ecs);
        if (!gcomp || !readable(gcomp + 0x2A, 1)) return 0;
        const uint8_t genderByte = *reinterpret_cast<const uint8_t*>(gcomp + 0x2A);

        uint32_t reqHandle = 0xFFFFFFFFu;
        uint8_t  reused    = 0;
        reinterpret_cast<ReqAllocFn>(g_base + kReqAllocRva)(&reqHandle, &reused, genderByte);
        if (static_cast<uint16_t>(reqHandle) == 0xFFFFu) return 0;

        reinterpret_cast<ReqInitFn>(g_base + kReqInitRva)(reqHandle);
        reinterpret_cast<ReqAttachFn>(g_base + kReqAttachRva)(cped, reqHandle);

        int ops = 0;
        if (removeItems && removeCount > 0) {
            auto fnRem = reinterpret_cast<ReqRemoveFn>(g_base + kReqRemoveRva);
            for (uint32_t i = 0; i < removeCount; ++i) {
                if (removeItems[i] && fnRem(removeItems[i], reqHandle)) {
                    ++ops;
                }
            }
        }
        if (addPairs && addCount > 0) {
            auto fnAdd = reinterpret_cast<ReqAddFn>(g_base + kReqAddRva);
            for (uint32_t i = 0; i < addCount; ++i) {
                if (addPairs[i].item) {
                    const uint32_t pair[2] = {addPairs[i].item, addPairs[i].pack ? addPairs[i].pack : kBasePack};
                    if (fnAdd(pair, reqHandle, 0, 0)) {
                        ++ops;
                    }
                }
            }
        }

        if (ops == 0) {
            reinterpret_cast<ReqReleaseFn>(g_base + kReqReleaseRva)(reqHandle);
            return 0;
        }

        uint32_t completeCtx[2] = {pedPoolHandle, reqHandle};
        uint32_t failCtx        = reqHandle;
        alignas(16) Delegate onComplete{
            completeCtx,
            g_base + kReqOnCompleteRva,
            g_base + kReqCopy8Rva,
            g_base + kReqDestroyRva
        };
        alignas(16) Delegate onFail{
            &failCtx,
            g_base + kReqOnFailRva,
            g_base + kReqCopy4Rva,
            g_base + kReqDestroyRva
        };

        const uint8_t ok = reinterpret_cast<ReqSubmitFn>(g_base + kReqSubmitRva)(reqHandle, 1, &onComplete, &onFail);
        if (!ok) {
            reinterpret_cast<ReqReleaseFn>(g_base + kReqReleaseRva)(reqHandle);
            return 0;
        }
        return ops;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        g_faulted = true;
        return 0;
    }
}
