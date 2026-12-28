// Layout and loop flags from VISE anim_player.hpp, revision 55d46f99.
// The module uses the SDK protocol only. See third_party/vise/LICENSE.
namespace playback {
namespace ids=ae::game::ids;
struct alignas(16) NativePlayback {
    uint64_t header{};
    uint32_t dict{},clip{};
    float phase{},rate{1.f},weight{1.f};
    uint32_t filter{};
    float blendIn{.25f},blendOut{.25f};
    int32_t duration{-1};
    uint8_t timing[12]{};
    uint64_t flags{1},secondary{},ik{};
    float blendOverride{-1.f};
    uint8_t positionAndExtras[60]{};
};
static_assert(sizeof(NativePlayback)==0x90 && alignof(NativePlayback)==16);
static_assert(offsetof(NativePlayback,dict)==8 && offsetof(NativePlayback,clip)==12);
static_assert(offsetof(NativePlayback,flags)==0x38 && offsetof(NativePlayback,ik)==0x48 &&
              offsetof(NativePlayback,blendOverride)==0x50);

struct GameTracks final : ae::runtime::Tracks {
    using U32=uint32_t;
    static bool available() {
        using namespace ids;
        for (auto native:{DOES_ANIM_DICT_EXIST,REQUEST_ANIM_DICT,HAS_ANIM_DICT_LOADED,REMOVE_ANIM_DICT,
                          PLAY_ENTITY_SCRIPTED_ANIM,IS_ENTITY_PLAYING_ANIM,STOP_ANIM_TASK,
                          _GET_PED_HEIGHT,GET_PED_BONE_COORDS,SET_IK_TARGET,GET_GAME_TIMER})
            if (!nativeExists(native)) return false;
        return true;
    }
    bool exists(U32 dict) override { return vh::invoke<BOOL>(ids::DOES_ANIM_DICT_EXIST,dict)!=FALSE; }
    // One loop from each distinct style. Each dictionary contains BOTH authored roles.
    // Keys checked against ViceHook 0.30.0, menu/cliplist.h, and the VISE menu fixture.
    static constexpr U32 loops[2][3]{
        {0xCDBDE0B8,0x0E8F34B5,0x5469206A}, {0x107952FE,0x9BC64F18,0x14192751}
    };
    // Several consumers can probe on the same frame. This hint never loads a
    // dictionary or reserves a partner. Admission always checks the pair again.
    struct PairHint {
        uint64_t generation{},sampled{};
        Ped lead{};
        bool ready{};
    } hint;
    static bool pairNatives() {
        return GameVenue::pairAvailable() && nativeExists(nid::IS_PED_MALE) &&
               nativeExists(ids::DOES_ANIM_DICT_EXIST);
    }
    bool pairReady(uint64_t generation,uint64_t now) {
        if (!generation) return false;
        const auto lead=nat::playerPedId();
        if (hint.generation==generation && hint.lead==lead && now-hint.sampled<1000)
            return hint.ready;
        hint={generation,now,lead,false};
        if (!pairNatives() || !nat::doesEntityExist(lead) || !nat::isPedAPlayer(lead)) return false;
        for (auto dict:loops[nat::isPedMale(lead)?1:0])
            if (exists(dict)) { hint.ready=true; break; }
        return hint.ready;
    }
    std::vector<AeStep> pairSteps(AeActor lead,AeActor guest) {
        if (!pairNatives() || !g_venue.dancePair(lead,guest)) return {};
        const auto reverse=nat::isPedMale(GameVenue::ref(lead));
        constexpr U32 first=0xB7077837,second=0x99B3CDAE;
        std::vector<AeStep> result;
        for (auto dict:loops[reverse?1:0])
            if (exists(dict)) result.push_back({dict,reverse?second:first,reverse?first:second});
        return result;
    }
    std::optional<float> phase(AeActor a,U32 dict,U32 clip) override {
        if (!GameVenue::samePed(a) || !nativeExists(ids::GET_ENTITY_ANIM_CURRENT_TIME)) return {};
        const auto value=vh::invoke<float>(ids::GET_ENTITY_ANIM_CURRENT_TIME,GameVenue::ref(a),dict,clip);



        return value;
    }
    void request(U32 dict) override { vh::invoke<void>(ids::REQUEST_ANIM_DICT,dict); }
    bool loaded(U32 dict) override { return vh::invoke<BOOL>(ids::HAS_ANIM_DICT_LOADED,dict)!=FALSE; }
    void release(U32 dict) override { vh::invoke<void>(ids::REMOVE_ANIM_DICT,dict); }
    void play(AeActor a,U32 dict,U32 clip,bool seated) override {
        NativePlayback params{};
        params.dict=dict; params.clip=clip;
        params.ik=seated?1:0; // authored feet on seat, no global IK changes
        vh::invoke<void>(ids::PLAY_ENTITY_SCRIPTED_ANIM,GameVenue::ref(a),&params);
    }
    bool playing(AeActor a,U32 dict,U32 clip) override {
        return vh::invoke<BOOL>(ids::IS_ENTITY_PLAYING_ANIM,GameVenue::ref(a),dict,clip,1)!=FALSE;
    }
    void stop(AeActor a,U32 dict,U32 clip) override {
        if (GameVenue::samePed(a))
            vh::invoke<void>(ids::STOP_ANIM_TASK,GameVenue::ref(a),dict,clip,-4.f);
    }
    void stopForReturn(AeActor a,U32 dict,U32 clip) override {
        stop(a,dict,clip);
        // PLAY_ENTITY_SCRIPTED_ANIM can outlive the task. Address only the
        // exact animation we started, before releasing its dictionary.
        if (nativeExists(ids::STOP_ENTITY_ANIM) && GameVenue::samePed(a) &&
            playing(a,dict,clip) && GameVenue::samePed(a))
            vh::invoke<void>(ids::STOP_ENTITY_ANIM,GameVenue::ref(a),dict,clip,-4.f);
    }
    float height(AeActor a) override {
        const auto height=vh::invoke<float>(ids::_GET_PED_HEIGHT,GameVenue::ref(a));



        return height;
    }
    bool male(AeActor a) override { return nat::isPedMale(GameVenue::ref(a)); }
    float wristZ(AeActor a,U32 bone) override {
        return vh::invoke<Vector3>(ids::GET_PED_BONE_COORDS,GameVenue::ref(a),bone,Vector3{}).z;
    }
























    void target(AeActor a,U32 arm,AePoint p) override {





        vh::invoke<void>(ids::SET_IK_TARGET,GameVenue::ref(a),arm,Ped{},-1,GameVenue::vector(p),1,135,135);
    }
    void face(AeActor a,float yaw) override { nat::setEntityHeading(GameVenue::ref(a),yaw); }
};
}
static playback::GameTracks g_tracks;
