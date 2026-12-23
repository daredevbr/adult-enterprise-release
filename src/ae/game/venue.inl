struct GameVenue final : ae::runtime::Venue {
    using Body=ae::runtime::Body;
    using U32=uint32_t;
    static Ped ref(AeActor a) { return {a.a,a.b}; }
    static Vector3 vector(AePoint p) { return {p.x,p.y,p.z}; }
    static AePoint point(Vector3 p) { return {p.x,p.y,p.z}; }
    static bool available() {
        using namespace ae::game::ids;
        return nativeExists(_IS_ENTITY_FROZEN) && nativeExists(IS_ENTITY_VISIBLE) &&
               nativeExists(SET_ENTITY_COORDS_NO_OFFSET) && nativeExists(SET_ENTITY_NO_COLLISION_ENTITY) &&
               nativeExists(nid::GET_PED_NEARBY_PEDS) && nativeExists(GET_ROOM_KEY_FROM_ENTITY);
    }
    static bool samePed(AeActor a) {
        return ref(a).valid() && nat::doesEntityExist(ref(a)) && nat::getEntityModel(ref(a))==a.model;
    }
    static Entity storyIndex(Ped ped,U32 key) {
        using namespace ae::game::ids;
        // READY describes configuration. Require a reversible live binding.
        const auto index=vh::invoke<Entity>(_QUERY_PERSCHAR_INDEX_FROM_HASH,key);
        if (!index.valid() || !vh::invoke<BOOL>(_IS_PERSISTENT_CHARACTER_VALID,index) ||
            vh::invoke<Ped>(_GET_PERSCHAR_PED_INDEX,index)!=ped) return {};
        const auto inverse=vh::invoke<Entity>(_GET_PERSCHAR_INDEX_FROM_PED_INDEX,ped);
        if (inverse!=index || !vh::invoke<BOOL>(_IS_PERSISTENT_CHARACTER_VALID,inverse) ||
            vh::invoke<U32>(_GET_PERSCHAR_INFO_HASH,inverse)!=key ||
            vh::invoke<Ped>(_GET_PERSCHAR_PED_INDEX,inverse)!=ped) return {};
        return index;
    }
    static bool storyModel(AeActor actor,ae::game::StoryActor profile) {
        return nat::isPedMale(ref(actor))==profile.male &&
               vh::invoke<uint64_t>(ae::game::ids::_GET_PERSCHAR_MODEL_NAME,profile.persChar)==actor.model;
    }
    static bool storyPair(AeActor active,AeActor guest) {
        using namespace ae::game::ids;
        if (!ae::game::distinctPair(active,guest) || !samePed(active) || !samePed(guest) ||
            nat::playerPedId()!=ref(active) || !nat::isPedAPlayer(ref(active)) ||
            !safety::isAdultLivingHumanPed(ref(active)) || !safety::isAdultLivingHumanPed(ref(guest))) return false;
        for (auto id:{_GET_PLAYER_CHARACTER_HASH,_GET_PARTNER_PLAYER_CHARACTER_HASH,_GET_PARTNER_PED,
                      _QUERY_PERSCHAR_INDEX_FROM_HASH,_IS_PERSISTENT_CHARACTER_VALID,_GET_PERSCHAR_PED_INDEX,
                      _GET_PERSCHAR_INDEX_FROM_PED_INDEX,_GET_PERSCHAR_INFO_HASH,_GET_PERSCHAR_MODEL_NAME,
                      nid::IS_PED_MALE}) if (!nativeExists(id)) return false;
        const U32 key=vh::invoke<U32>(_GET_PLAYER_CHARACTER_HASH,0u);
        const bool male=key==ae::game::man.persChar;
        const auto first=male?ae::game::man:ae::game::woman;
        const auto second=male?ae::game::woman:ae::game::man;
        if (key!=first.persChar || vh::invoke<U32>(_GET_PARTNER_PLAYER_CHARACTER_HASH)!=second.persChar ||
            vh::invoke<Ped>(_GET_PARTNER_PED)!=ref(guest)) return false;
        if (!storyModel(active,first) || !storyModel(guest,second)) return false;
        const auto playerIndex=storyIndex(ref(active),first.persChar);
        if (!playerIndex.valid()) return false;
        const auto partnerIndex=storyIndex(ref(guest),second.persChar);
        if (!partnerIndex.valid() || playerIndex==partnerIndex) return false;
        return nat::playerPedId()==ref(active) && vh::invoke<Ped>(_GET_PARTNER_PED)==ref(guest) &&
               vh::invoke<U32>(_GET_PLAYER_CHARACTER_HASH,0u)==first.persChar &&
               vh::invoke<U32>(_GET_PARTNER_PLAYER_CHARACTER_HASH)==second.persChar &&
               samePed(active) && samePed(guest);
    }
    std::optional<Body> gestureGuest(AeActor active,AeActor guest) override {
        auto body=inspect(guest);
        if (body && !body->eligible && storyPair(active,guest)) body->eligible=true;
        return body;
    }
    std::optional<Body> inspect(AeActor a) override {
        if (!samePed(a)) return {};
        using namespace ae::game::ids;
        auto ped=ref(a);
        auto pos=point(nat::getEntityCoords(ped));
        return Body{a,{pos,nat::getEntityHeading(ped)},vh::invoke<U32>(GET_ROOM_KEY_FROM_ENTITY,ped),
                    vh::invoke<BOOL>(IS_ENTITY_VISIBLE,ped)!=FALSE,vh::invoke<BOOL>(_IS_ENTITY_FROZEN,ped)!=FALSE,
                    safety::isAdultLivingHumanPed(ped) && (!nat::isPedAPlayer(ped) || ped==nat::playerPedId())};
    }
    bool nearby(const AeRequest& r,std::vector<Body>& crowd) override {
        const auto player=ref(r.player),guest=ref(r.guest);
        const auto ok=nat::forEachNearbyPed(player,[&](Ped ped) {
            if (ped==player || ped==guest || !nat::doesEntityExist(ped)) return;
            Body b{};
            b.who={ped.a,ped.b,nat::getEntityModel(ped)};
            b.pose.at=point(nat::getEntityCoords(ped));
            if (r.kind==AE_POLE || r.kind==AE_SEATED) {
                b.visible=vh::invoke<BOOL>(ae::game::ids::IS_ENTITY_VISIBLE,ped)!=FALSE;
                b.eligible=b.who.model && !nat::isPedAPlayer(ped) &&
                           nat::isPedHuman(ped) && !nat::isPedDeadOrDying(ped);
            }
            crowd.push_back(b);
        });



        return ok;
    }
    void freeze(AeActor a,bool frozen) override {
        if (samePed(a)) nat::freezeEntityPosition(ref(a),frozen);
    }
    void move(AeActor a,AePose pose) override {
        if (!samePed(a)) return;
        vh::invoke<void>(ae::game::ids::SET_ENTITY_COORDS_NO_OFFSET,ref(a),vector(pose.at),
                         FALSE,FALSE,FALSE,-1.f);
        nat::setEntityHeading(ref(a),pose.yaw);
    }








    void visible(AeActor a,bool enabled) override {
        if (samePed(a)) nat::setEntityVisible(ref(a),enabled);



    }
    void separate(AeActor a,AeActor b) override {
        vh::invoke<void>(ae::game::ids::SET_ENTITY_NO_COLLISION_ENTITY,ref(a),ref(b),TRUE);
    }
    void shade(U32 alpha) override {
        if (alpha) drawRect(0,0,1,1,0x09070B00u|std::min(255u,alpha));
    }
};
static GameVenue g_venue;
