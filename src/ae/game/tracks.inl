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
