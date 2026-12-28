// src/audio_engine.h — Zero-external-lib XAudio2 3D-panned WAV sound engine for OStimGTA.
// Dynamically loads xaudio2_9.dll (fallback xaudio2_8.dll) via LoadLibraryW + GetProcAddress
// into a process-persistent PersistentXAudioCtx (published via __ADULTENTERPRISE_XAUDIO_CTX_V1) with
// process-heap active PCM buffers. NEVER touches XAudio2/COM or calls FreeLibrary under
// DllMain Loader Lock, eliminating 100% of ViceHook Insert reload deadlocks and audio UAFs.
// Adult Enterprise, 2026-12-27. Port of pack routing, individual volume,
// waveform sync and fades from charleskleinman/OStimGTA 5.7.0 baf15f5f
// (GPL-3.0-only). AE keeps its v1 persistent context unchanged. See NOTICE.md.
#pragma once

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <xaudio2.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <vector>

#include "natives.h"
#include "ae/game/voice_files.hpp"

namespace ostim {

class AudioEngine {
public:
    static constexpr int         kMaxVoices         = 16;
    static constexpr float       kPi                = 3.14159265358979323846f;
    static constexpr uint32_t    kPersistentMagic   = 0x4F534155u;  // "OSAU"
    static constexpr uint32_t    kPersistentVersion = 1u;
    static constexpr const char* kPersistentEnvVar  = "__ADULTENTERPRISE_XAUDIO_CTX_V1";

    struct PersistentVoiceSlot {
        IXAudio2SourceVoice* voice;
        uint16_t             channels;
        uint32_t             sampleRate;
        uint16_t             bitsPerSample;
        ULONGLONG            startedTick;
        uint8_t*             activePcm;
        size_t               activePcmCap;
    };

    struct PersistentXAudioCtx {
        uint32_t                magic;
        uint32_t                version;
        HMODULE                 xaudioMod;
        IXAudio2*               xaudio;
        IXAudio2MasteringVoice* masterVoice;
        uint32_t                masterChannels;
        uint32_t                voiceCount;
        PersistentVoiceSlot     voices[kMaxVoices];
    };
    static_assert(std::is_trivially_copyable_v<PersistentXAudioCtx>,
                  "PersistentXAudioCtx must be trivially copyable for SEH peek");

    AudioEngine() = default;
    // Safe no-op with respect to XAudio2/COM: NEVER calls any XAudio2 method, FreeLibrary,
    // or HeapFree on PersistentXAudioCtx / activePcm (may run under DllMain Loader Lock).
    ~AudioEngine() = default;

    AudioEngine(const AudioEngine&) = delete;
    AudioEngine& operator=(const AudioEngine&) = delete;

    // Initializes or reattaches to process-persistent XAudio2 (MUST run on script thread,
    // NEVER under Loader Lock) and indexes .wav clips under `<baseDir>\sounds\`.
    bool init(const std::wstring& baseDir) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (ready_ && ctx_) return true;

        // Best-effort COM init via dynamic ole32.dll lookup (no ole32.lib static link needed)
        initComDynamic();

        PersistentXAudioCtx* ctx = findPersistentCtx();
        if (ctx) {
            // Reattach to existing process-persistent XAudio2 instance; stop any voices
            // safely OUTSIDE Loader Lock before loading new clips.
            stopAllCtxVoices(ctx);
        } else {
            // First load in this process: load XAudio2 (2.9 on Win10/11, fallback 2.8)
            HMODULE xaudioMod = LoadLibraryW(L"xaudio2_9.dll");
            if (!xaudioMod) xaudioMod = LoadLibraryW(L"xaudio2_8.dll");
            if (!xaudioMod) return false;

            using XAudio2CreateFn = HRESULT(WINAPI*)(IXAudio2**, UINT32, XAUDIO2_PROCESSOR);
            auto createFn = reinterpret_cast<XAudio2CreateFn>(
                GetProcAddress(xaudioMod, "XAudio2Create"));
            if (!createFn) {
                FreeLibrary(xaudioMod);
                return false;
            }

            IXAudio2* xa = nullptr;
            if (FAILED(createFn(&xa, 0, XAUDIO2_DEFAULT_PROCESSOR)) || !xa) {
                FreeLibrary(xaudioMod);
                return false;
            }

            IXAudio2MasteringVoice* mv = nullptr;
            if (FAILED(xa->CreateMasteringVoice(&mv)) || !mv) {
                guardedReleaseXAudio(xa);
                FreeLibrary(xaudioMod);
                return false;
            }

            // Pin xaudio2 DLL for process lifetime so it NEVER unloads under Loader Lock
            HMODULE pinnedMod = nullptr;
            GetModuleHandleExW(
                GET_MODULE_HANDLE_EX_FLAG_PIN | GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,
                reinterpret_cast<LPCWSTR>(createFn),
                &pinnedMod);

            ctx = static_cast<PersistentXAudioCtx*>(
                HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, sizeof(PersistentXAudioCtx)));
            if (!ctx) {
                guardedDestroyMasteringVoice(mv);
                guardedReleaseXAudio(xa);
                return false;
            }

            XAUDIO2_VOICE_DETAILS masterDetails{};
            mv->GetVoiceDetails(&masterDetails);
            const uint32_t dstCh = std::max<uint32_t>(1u, std::min<uint32_t>(masterDetails.InputChannels, 8u));

            ctx->magic          = kPersistentMagic;
            ctx->version        = kPersistentVersion;
            ctx->xaudioMod      = pinnedMod ? pinnedMod : xaudioMod;
            ctx->xaudio         = xa;
            ctx->masterVoice    = mv;
            ctx->masterChannels = dstCh;
            ctx->voiceCount     = kMaxVoices;

            char envBuf[48] = {};
            std::snprintf(envBuf, sizeof(envBuf), "%llX",
                          static_cast<unsigned long long>(reinterpret_cast<uintptr_t>(ctx)));
            SetEnvironmentVariableA(kPersistentEnvVar, envBuf);
        }

        ctx_            = ctx;
        masterChannels_ = std::max<uint32_t>(1u, std::min<uint32_t>(ctx_->masterChannels, 8u));
        ctx_->masterVoice->SetVolume(muted_ ? 0.0f : volume_);

        // Resolve sounds root (supports passing either `...\OStimGTA` or `...\OStimGTA\sounds`)
        playback_ = {};
        files_.clear();

        std::wstring soundsRoot = trimTrailingSlash(baseDir);
        if (!endsWithInsensitive(soundsRoot, L"\\sounds")) {
            soundsRoot += L"\\sounds";
        }

        files_.load(soundsRoot);

        rngState_ = static_cast<uint32_t>(GetTickCount64() & 0xFFFFFFFFULL) | 1u;
        ready_    = true;
        return true;
    }

    // UTF-8 overload for callers holding std::string paths
    bool init(const std::string& baseDirUtf8) {
        return init(utf8ToWide(baseDirUtf8));
    }

    // Loader-lock-safe detach: NEVER calls any XAudio2 method, NEVER calls FreeLibrary,
    // and NEVER frees PersistentXAudioCtx or activePcm (which live for the process lifetime).
    void shutdown(bool /*processTerminating*/ = false) {
        std::lock_guard<std::mutex> lock(mtx_);
        ready_ = false;
        ctx_   = nullptr;
        playback_ = {};
        files_.clear();
    }

    void setVoicePackFemale(const std::string& pack) {
        std::lock_guard<std::mutex> lock(mtx_);
        femalePack_ = pack.empty() ? "default" : pack;
    }

    void setVoicePackMale(const std::string& pack) {
        std::lock_guard<std::mutex> lock(mtx_);
        malePack_ = pack.empty() ? "default" : pack;
    }

    std::vector<std::string> listVoicePacks(bool female) const {
        std::lock_guard<std::mutex> lock(mtx_);
        return files_.bank.list(female);
    }

    size_t customVoicePackCount() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return files_.bank.packs.size();
    }

    void setVoiceVolumes(float female, float male) {
        std::lock_guard<std::mutex> lock(mtx_);
        femaleVolume_ = ae::game::voice::level(female);
        maleVolume_ = ae::game::voice::level(male);
    }

    ae::game::VoicePose sampleVoice(const ae::game::VoiceOwner& owner) const {
        std::lock_guard<std::mutex> lock(mtx_);
        ae::game::VoicePose pose{};
        if (ready_ && ctx_ && !muted_ && volume_ > .001f && moanVolume_ > .001f)
            pose = playback_.sample(owner, GetTickCount64());
        // Keep the binding across gaps so silence doesn't reset pose blending.
        pose.owner = owner;
        return pose;
    }

    // Script thread only. Never consult XAudio or take this lock on the face hook.
    void tickVoices() {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!ready_ || !ctx_) return;
        const auto now = GetTickCount64();
        for (size_t i=0; i<playback_.tracks.size(); ++i) {
            auto& track = playback_.tracks[i];
            if (!track.owner.valid()) continue;
            auto* voice = ctx_->voices[i].voice;
            if (!voice) { track = {}; continue; }
            const float fade = track.fade(now);
            if (track.fading && fade <= 0.f) {
                guardedStopVoice(voice);
                track = {};
                continue;
            }
            const float profile = track.overrideGain >= 0.f ? track.overrideGain :
                                  track.female ? femaleVolume_ : maleVolume_;
            const float gain = moanVolume_ * profile * fade;
            if (gain != track.volume) {
                voice->SetVolume(gain);
                track.volume = gain;
            }
            if (now >= track.start && static_cast<float>(now-track.start) > track.duration+1150.f)
                track = {};
        }
    }

    void setVolume(float vol) {
        std::lock_guard<std::mutex> lock(mtx_);
        volume_ = ae::game::voice::level(vol);
        if (ctx_ && ctx_->masterVoice) {
            ctx_->masterVoice->SetVolume(muted_ ? 0.0f : volume_);
        }
    }

    float getVolume() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return volume_;
    }

    void setMoanVolume(float vol) {
        std::lock_guard<std::mutex> lock(mtx_);
        moanVolume_ = ae::game::voice::level(vol);
    }

    float getMoanVolume() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return moanVolume_;
    }

    void setSfxVolume(float vol) {
        std::lock_guard<std::mutex> lock(mtx_);
        sfxVolume_ = ae::game::voice::level(vol);
    }

    float getSfxVolume() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return sfxVolume_;
    }

    void setMuted(bool muted) {
        std::lock_guard<std::mutex> lock(mtx_);
        muted_ = muted;
        if (ctx_ && ctx_->masterVoice) {
            ctx_->masterVoice->SetVolume(muted_ ? 0.0f : volume_);
        }
    }

    bool isMuted() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return muted_;
    }

    bool isReady() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return ready_ && ctx_ != nullptr;
    }

    size_t totalClipsLoaded() const {
        std::lock_guard<std::mutex> lock(mtx_);
        return files_.bank.total;
    }

    // Script-thread playback stop (NEVER call from DllMain!).
    void stopAll() {
        std::lock_guard<std::mutex> lock(mtx_);
        if (ctx_) {
            stopAllCtxVoices(ctx_);
        }
        playback_ = {};
    }

    void stop() { stopAll(); }

    // Plays a random cached WAV clip from `cat` with 3D stereo panning & distance attenuation.
    // Copies PCM bytes into the voice slot's process-persistent HeapAlloc buffer BEFORE
    // submitting so unloading OStimGTA.asi mid-playback cannot cause a use-after-free.
    bool playCategory(const std::string& cat,
                      Vector3 soundPos,
                      Vector3 camPos,
                      float camYawRad,
                      float pitchScale = 1.0f,
                      ae::game::VoiceRequest request = {}) {
        std::lock_guard<std::mutex> lock(mtx_);
        if (!ready_ || !ctx_ || !ctx_->xaudio || !ctx_->masterVoice || muted_ || volume_ <= 0.001f) {
            return false;
        }

        const auto kind = ae::game::voice::identify(cat, request);
        const bool isVocal = kind != ae::game::VoiceKind::none;
        const float catVol = isVocal
            ? ae::game::voice::gain(request, moanVolume_, femaleVolume_, maleVolume_)
            : sfxVolume_;
        if (catVol <= .001f || !std::isfinite(camYawRad)) return false;

        // Compute distance attenuation & stereo panning from (soundPos - camPos) and camRight
        const float dx   = soundPos.x - camPos.x;
        const float dy   = soundPos.y - camPos.y;
        const float dz   = soundPos.z - camPos.z;
        const float dist = std::sqrt(dx * dx + dy * dy + dz * dz);

        constexpr float kRefDist = 1.25f;
        constexpr float kMaxDist = 28.0f;
        if (!std::isfinite(dist) || dist >= kMaxDist) return false;

        float atten = 1.0f;
        if (dist > kRefDist) {
            atten = 1.0f / (1.0f + 0.24f * (dist - kRefDist));
            const float edgeFade = std::clamp((kMaxDist - dist) / 4.0f, 0.0f, 1.0f);
            atten *= edgeFade;
        }
        atten = std::clamp(atten, 0.0f, 1.0f);
        if (atten <= 0.005f) return false;

        // GTA VI camera right vector from yaw: right = (cos(yaw), sin(yaw), 0)
        float pan = 0.0f;
        if (dist > 0.05f) {
            const float rx = std::cos(camYawRad);
            const float ry = std::sin(camYawRad);
            pan = std::clamp((dx * rx + dy * ry) / dist, -1.0f, 1.0f);
        }

        // Constant-power stereo pan law
        const float panAngle  = (pan + 1.0f) * 0.25f * kPi;
        const float leftGain  = std::cos(panAngle) * atten;
        const float rightGain = std::sin(panAngle) * atten;

        const std::string_view selected = request.owner.valid() && !request.pack.empty()
            ? request.pack : std::string_view(request.female ? femalePack_ : malePack_);
        const auto* chosen = files_.select(cat,kind,request.female,selected,pitchScale,[this]{return nextRand();});
        if (!chosen) return false;
        const auto& clip = *chosen;
        WAVEFORMATEX wfx{};
        wfx.wFormatTag = WAVE_FORMAT_PCM;
        wfx.nChannels = clip.channels;
        wfx.nSamplesPerSec = clip.rate;
        wfx.wBitsPerSample = 16;
        wfx.nBlockAlign = static_cast<uint16_t>(clip.channels*2);
        wfx.nAvgBytesPerSec = clip.rate*wfx.nBlockAlign;

        // Even an idle voice can have a short facial release tail. Retain
        // only its value, never its binding, if this channel is recycled.
        const auto held = playback_.sample(request.owner, GetTickCount64());
        // Acquire an idle voice (preferring matching channel/rate/bits) or steal oldest voice
        PersistentVoiceSlot* slot = acquireVoiceSlotLocked(wfx);
        if (!slot || !slot->voice) return false;

        // Stop & flush BEFORE touching slot->activePcm so XAudio2 is not reading it
        const auto index = static_cast<size_t>(slot - ctx_->voices);
        playback_.tracks[index] = {};
        guardedStopVoice(slot->voice);
        XAUDIO2_VOICE_STATE stopped{};
        slot->voice->GetState(&stopped, XAUDIO2_VOICE_NOSAMPLESPLAYED);
        if (stopped.BuffersQueued) return false;

        const size_t needBytes = clip.pcm.size();
        if (!ensureSlotPcmCapacity(*slot, needBytes)) {
            return false;
        }
        std::memcpy(slot->activePcm, clip.pcm.data(), needBytes);

        const float clampedPitch = std::clamp(std::isfinite(pitchScale) ? pitchScale : 1.0f, 0.5f, 2.0f);
        if (FAILED(slot->voice->SetFrequencyRatio(clampedPitch)) ||
            FAILED(slot->voice->SetVolume(catVol))) return false;

        // Apply stereo output matrix (supports both mono and stereo WAV clips onto 1..8 channel output)
        const uint32_t srcCh = wfx.nChannels;
        const uint32_t dstCh = masterChannels_;
        float matrix[16] = {};  // max 2 * 8 = 16 floats
        if (dstCh == 1) {
            if (srcCh == 1) {
                matrix[0] = atten;
            } else {
                matrix[0] = atten * 0.5f;
                matrix[1] = atten * 0.5f;
            }
        } else {
            // Element layout: matrix[dstChannel * srcChannels + srcChannel]
            if (srcCh == 1) {
                matrix[0] = leftGain;   // dst 0 (FL) <- src 0
                matrix[1] = rightGain;  // dst 1 (FR) <- src 0
            } else {
                constexpr float kInvSqrt2 = 0.70710678f;
                matrix[0] = leftGain  * kInvSqrt2;  // dst 0 <- src 0
                matrix[1] = leftGain  * kInvSqrt2;  // dst 0 <- src 1
                matrix[2] = rightGain * kInvSqrt2;  // dst 1 <- src 0
                matrix[3] = rightGain * kInvSqrt2;  // dst 1 <- src 1
            }
        }
        if (FAILED(slot->voice->SetOutputMatrix(ctx_->masterVoice, srcCh, dstCh, matrix))) return false;

        XAUDIO2_BUFFER buf{};
        buf.AudioBytes = static_cast<UINT32>(needBytes);
        buf.pAudioData = slot->activePcm;
        buf.Flags      = XAUDIO2_END_OF_STREAM;

        if (FAILED(slot->voice->SubmitSourceBuffer(&buf))) {
            return false;
        }
        if (FAILED(slot->voice->Start(0))) {
            guardedStopVoice(slot->voice);
            return false;
        }

        slot->startedTick = GetTickCount64();
        playback_.started(index,request,kind,clip.lip,clip.durationMs()/clampedPitch,
                          clampedPitch,catVol,slot->startedTick,held);
        return true;
    }

private:
    // Pure-C SEH helpers (ZERO C++ objects with destructors inside __try!)
    static bool guardedPeekCtx(uintptr_t addr, PersistentXAudioCtx* out) {
        if (addr < 0x10000 || !out) return false;
        __try {
            std::memcpy(out, reinterpret_cast<const void*>(addr), sizeof(PersistentXAudioCtx));
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    static void guardedStopVoice(IXAudio2SourceVoice* v) {
        if (!v) return;
        __try {
            v->Stop(0);
            v->FlushSourceBuffers();
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static void guardedDestroySourceVoice(IXAudio2SourceVoice* v) {
        if (!v) return;
        __try {
            v->Stop(0);
            v->FlushSourceBuffers();
            v->DestroyVoice();
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static void guardedDestroyMasteringVoice(IXAudio2MasteringVoice* mv) {
        if (!mv) return;
        __try {
            mv->DestroyVoice();
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static void guardedReleaseXAudio(IXAudio2* xa) {
        if (!xa) return;
        __try {
            xa->StopEngine();
            xa->Release();
        } __except (EXCEPTION_EXECUTE_HANDLER) {}
    }

    static PersistentXAudioCtx* findPersistentCtx() {
        char envBuf[48] = {};
        const DWORD n = GetEnvironmentVariableA(kPersistentEnvVar, envBuf, static_cast<DWORD>(sizeof(envBuf)));
        if (n == 0 || n >= sizeof(envBuf)) return nullptr;
        const uintptr_t addr = static_cast<uintptr_t>(_strtoui64(envBuf, nullptr, 16));
        if (addr < 0x10000) return nullptr;

        MEMORY_BASIC_INFORMATION mbi{};
        if (!VirtualQuery(reinterpret_cast<const void*>(addr), &mbi, sizeof(mbi)) ||
            mbi.State != MEM_COMMIT || (mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS))) {
            return nullptr;
        }
        if (addr + sizeof(PersistentXAudioCtx) >
            reinterpret_cast<uintptr_t>(mbi.BaseAddress) + mbi.RegionSize) {
            return nullptr;
        }

        PersistentXAudioCtx probe{};
        if (!guardedPeekCtx(addr, &probe)) return nullptr;
        if (probe.magic != kPersistentMagic || probe.version != kPersistentVersion ||
            !probe.xaudio || !probe.masterVoice) {
            return nullptr;
        }
        return reinterpret_cast<PersistentXAudioCtx*>(addr);
    }

    static void stopAllCtxVoices(PersistentXAudioCtx* ctx) {
        if (!ctx) return;
        for (int i = 0; i < kMaxVoices; ++i) {
            if (ctx->voices[i].voice) {
                guardedStopVoice(ctx->voices[i].voice);
                ctx->voices[i].startedTick = 0;
            }
        }
    }

    static bool ensureSlotPcmCapacity(PersistentVoiceSlot& slot, size_t needBytes) {
        if (needBytes == 0) return false;
        if (slot.activePcm && slot.activePcmCap >= needBytes) return true;
        const size_t newCap = std::max<size_t>(needBytes, std::max<size_t>(slot.activePcmCap * 2u, 65536u));
        HANDLE heap = GetProcessHeap();
        void* mem = slot.activePcm
                        ? HeapReAlloc(heap, 0, slot.activePcm, newCap)
                        : HeapAlloc(heap, 0, newCap);
        if (!mem) return false;
        slot.activePcm    = static_cast<uint8_t*>(mem);
        slot.activePcmCap = newCap;
        return true;
    }

    static void initComDynamic() {
        HMODULE ole = GetModuleHandleW(L"ole32.dll");
        if (!ole) ole = LoadLibraryW(L"ole32.dll");
        if (!ole) return;
        using CoInitExFn = HRESULT(WINAPI*)(LPVOID, DWORD);
        auto fn = reinterpret_cast<CoInitExFn>(GetProcAddress(ole, "CoInitializeEx"));
        if (fn) {
            // COINIT_MULTITHREADED = 0x0; ignore RPC_E_CHANGED_MODE if already initialized on thread
            (void)fn(nullptr, 0x0u);
        }
    }

    static std::wstring utf8ToWide(const std::string& s) {
        if (s.empty()) return {};
        const int needed = MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
        if (needed <= 0) return {};
        std::wstring out(static_cast<size_t>(needed), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.data(), static_cast<int>(s.size()), out.data(), needed);
        return out;
    }

    static std::wstring trimTrailingSlash(std::wstring p) {
        while (!p.empty() && (p.back() == L'\\' || p.back() == L'/')) {
            p.pop_back();
        }
        return p;
    }

    static bool endsWithInsensitive(const std::wstring& s, const std::wstring& suffix) {
        if (s.size() < suffix.size()) return false;
        const size_t off = s.size() - suffix.size();
        for (size_t i = 0; i < suffix.size(); ++i) {
            if (towlower(s[off + i]) != towlower(suffix[i])) return false;
        }
        return true;
    }

    void destroyVoiceSlot(PersistentVoiceSlot& s) {
        if (s.voice) {
            guardedDestroySourceVoice(s.voice);
            s.voice = nullptr;
        }
        s.channels      = 0;
        s.sampleRate    = 0;
        s.bitsPerSample = 0;
        s.startedTick   = 0;
        // Keep s.activePcm / s.activePcmCap allocated in process heap for reuse
    }

    PersistentVoiceSlot* acquireVoiceSlotLocked(const WAVEFORMATEX& wfx) {
        if (!ctx_ || !ctx_->xaudio) return nullptr;

        int exactIdle  = -1;
        int emptySlot  = -1;
        int anyIdle    = -1;
        int oldestBusy = 0;
        ULONGLONG oldestTick = UINT64_MAX;

        for (int i = 0; i < kMaxVoices; ++i) {
            PersistentVoiceSlot& s = ctx_->voices[i];
            if (!s.voice) {
                if (emptySlot < 0) emptySlot = i;
                continue;
            }
            XAUDIO2_VOICE_STATE vst{};
            s.voice->GetState(&vst, XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if (vst.BuffersQueued == 0) {
                if (s.channels == wfx.nChannels &&
                    s.sampleRate == wfx.nSamplesPerSec &&
                    s.bitsPerSample == wfx.wBitsPerSample) {
                    exactIdle = i;
                    break;
                }
                if (anyIdle < 0) anyIdle = i;
            } else if (s.startedTick < oldestTick) {
                oldestTick = s.startedTick;
                oldestBusy = i;
            }
        }

        if (exactIdle >= 0) return &ctx_->voices[exactIdle];

        const int target = (emptySlot >= 0) ? emptySlot : ((anyIdle >= 0) ? anyIdle : oldestBusy);
        PersistentVoiceSlot& slot = ctx_->voices[target];

        // Reuse existing voice if channel count & bit depth match (just update sample rate)
        if (slot.voice &&
            slot.channels == wfx.nChannels &&
            slot.bitsPerSample == wfx.wBitsPerSample) {
            if (slot.sampleRate != wfx.nSamplesPerSec) {
                guardedStopVoice(slot.voice);
                if (SUCCEEDED(slot.voice->SetSourceSampleRate(wfx.nSamplesPerSec))) {
                    slot.sampleRate = wfx.nSamplesPerSec;
                    return &slot;
                }
            } else {
                return &slot;
            }
        }

        // Otherwise recreate source voice cleanly for the new channel layout (script thread only)
        playback_.tracks[target] = {};
        destroyVoiceSlot(slot);
        IXAudio2SourceVoice* v = nullptr;
        if (FAILED(ctx_->xaudio->CreateSourceVoice(&v, &wfx, 0, 2.0f, nullptr, nullptr, nullptr)) || !v) {
            return nullptr;
        }
        slot.voice         = v;
        slot.channels      = wfx.nChannels;
        slot.sampleRate    = wfx.nSamplesPerSec;
        slot.bitsPerSample = wfx.wBitsPerSample;
        slot.startedTick   = 0;
        return &slot;
    }

    uint32_t nextRand() {
        rngState_ ^= rngState_ << 13;
        rngState_ ^= rngState_ >> 17;
        rngState_ ^= rngState_ << 5;
        return rngState_;
    }

    mutable std::mutex                                     mtx_;
    PersistentXAudioCtx*                                   ctx_            = nullptr;
    uint32_t                                               masterChannels_ = 2;
    ae::game::voice::Files                                 files_;
    ae::game::voice::Playback<kMaxVoices>                  playback_;
    std::string                                            femalePack_ = "default";
    std::string                                            malePack_ = "default";
    float                                                  femaleVolume_ = 1.f;
    float                                                  maleVolume_ = 1.f;
    float                                                  volume_         = 0.85f;
    float                                                  moanVolume_     = 1.0f;
    float                                                  sfxVolume_      = 1.0f;
    bool                                                   muted_          = false;
    bool                                                   ready_          = false;
    uint32_t                                               rngState_       = 0x6D2B79F5u;
};

}  // namespace ostim
