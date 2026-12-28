// Script thread only. Studio commands must belong to this menu, scene and visit.
namespace studio=ae::game::studio;
static void syncStudioCamera() {
    if (!g_freeCam.isActive()) {
        g_studio.lens=studio::Lens::Normal;
        g_studio.subject=0;
        g_studio.roll=0;
        g_studio.dof=false;
        return;
    }
    if (!g_studio.directs())
        g_studio.lens=g_freeCam.isOrbit()?studio::Lens::Orbit:studio::Lens::Free;
    if (!g_freeCam.isOrbit() || size_t(g_studio.subject)>g_thread.actors().size()) g_studio.subject=0;
    g_studio.fov=g_freeCam.getFov();
    g_studio.roll=g_freeCam.roll();
}

static bool applyStudioLens() {
    if (g_studio.lens==studio::Lens::Normal) g_freeCam.disable();
    else {
        if (g_sceneZoomCam.isActive()) g_sceneZoomCam.disable();
        if (!g_freeCam.isActive()) {
            g_freeCam.setSpeed(g_cfg.freeCamSpeed);
            g_freeCam.setFov(g_cfg.freeCamFov);
            if (!g_freeCam.enable(g_thread.anchorPos(),g_thread.anchorHeadingRad())) {
                syncStudioCamera();
                g_viewDirty=true;
                sceneNotice("Câmera indisponível.","Camera unavailable.");
                return false;
            }
        }
        g_freeCam.setOrbit(g_studio.lens==studio::Lens::Orbit);
        g_freeCam.setRoll(g_studio.roll);
    }
    g_freeCamActive.store(g_freeCam.isActive(),std::memory_order_relaxed);
    syncKbFilterMode();
    return true;
}


// A pad request runs on the validated script frame, never on the key callback.
static void togglePadCinema() {
    if (!g_studio.serial || !sceneReady() || g_studio.paused) return;
    syncStudioCamera();
    g_studio.lens=g_studio.lens==studio::Lens::Director?studio::Lens::Normal:studio::Lens::Director;
    g_studio.subject=0;
    applyStudioLens();
    g_viewDirty=true;
}


static void studioCommand(const ui::UiCommand& cmd) {
    const bool direct=cmd.type==ui::UiCommandType::CAMERA_SELECT;
    const auto panel=direct?ui::UiPanel::SCENE_MENU:ui::UiPanel::STUDIO_MENU;
    if (!g_thread.isActive() || g_ui.currentPanel()!=panel || !ActivityControls::desktopFocused() ||
        !sceneReady() || !cmd.studioSerial || g_studio.serial!=cmd.studioSerial ||
        (!direct && !g_choices.current(sceneMenuContext(),cmd.studioSource))) return;
    syncStudioCamera();
    const auto before=g_studio.lens;
    const int row=direct?int(studio::Camera):cmd.intArg;
    int direction=cmd.subArg;
    if (direct) {
        if (cmd.intArg<0 || cmd.intArg>2 || cmd.intArg==int(before) || g_studio.directs()) return;
        direction=(int(before)+1)%3==cmd.intArg?1:-1;
    }
    if (!g_studio.adjust(cmd.studioSerial,row,direction,int(g_thread.actors().size()),cmd.intValue)) return;
    if ((g_studio.lens!=before || row==studio::Defaults) && !applyStudioLens()) return;
    switch (row) {
    case studio::Distance: case studio::Angle:
        if (g_studio.lens==studio::Lens::Orbit)
            g_freeCam.framePreset(g_thread.anchorHeadingRad(),g_studio.distance,g_studio.angle);
        break;
    case studio::Level: case studio::Roll: g_freeCam.setRoll(g_studio.roll); break;
    case studio::Fov: g_freeCam.setFov(g_studio.fov); break;
    case studio::Pause: case studio::Freeze: case studio::Unpause:
    case studio::Frame: case studio::FrameOrigin:
        g_skelMgr.previewPose(g_studio.paused,g_studio.frames);
        break;
    case studio::Expression: case studio::ClearExpression:
        g_thread.reapplyStudioFace();
        break;
    }
    g_viewDirty=true;
}

static Vector3 studioCenter(Vector3 anchor) {
    if (g_studio.serial && g_freeCam.isActive() && g_freeCam.isOrbit() && g_studio.subject>0) {
        const auto& actors=g_thread.actors();
        const auto index=size_t(g_studio.subject-1);
        if (index<actors.size()) {
            const auto pos=nat::getEntityCoords(actors[index].ped);
            if (std::isfinite(pos.x+pos.y+pos.z)) return pos;
        }
    }
    return anchor;
}
static bool studioEyes(int slot,Vector3& pos,Vector3* forward=nullptr) {
    const auto& actors=g_thread.actors();
    ae::game::eyes::Frame frame{};
    if (size_t(slot)>=actors.size() ||
        !g_skelMgr.readEyes(actors[slot].ped,skel::math::qpcSeconds(),frame)) return false;
    pos={frame.origin[0],frame.origin[1],frame.origin[2]};
    if (forward) *forward={frame.forward[0],frame.forward[1],frame.forward[2]};
    return true;
}
static float studioRange(Vector3 a,Vector3 b) {
    const float x=a.x-b.x, y=a.y-b.y, z=a.z-b.z;
    return std::sqrt(x*x+y*y+z*z);
}

// Direction never edits gameplay cameras or switches actors. Moving the camera
// uses only the current participant's published eyes or the bound scene anchor.
struct DirectorVisit {
    uint64_t serial{};
    float elapsed{},time{},probeAt{},radius{99};
    int shot{},angle{-1},distance{-1},face{-1};
    void frame(const studio::State& s,Vector3 center,float dt) {
        if (serial!=s.serial) { *this={}; serial=s.serial; }
        if (!s.paused && std::isfinite(dt)) {
            time+=std::clamp(dt,0.f,.25f);
            elapsed+=std::clamp(dt,0.f,.25f);
        }
        const auto& actors=g_thread.actors();
        int peak=-1;
        if (s.closeup) for (int i=0;i<int(actors.size());++i)
            if (actors[i].isClimaxing) { peak=i; break; }
        if (elapsed>=s.cut) { ++shot; elapsed=0; probeAt=0; }
        if (angle!=s.angle || distance!=s.distance || face!=peak) {
            angle=s.angle; distance=s.distance; face=peak; probeAt=0;
        }
        Vector3 aim=center;
        bool close=peak>=0 && studioEyes(peak,aim);
        if (!close) aim.z+=.86f;
        constexpr float cuts[]={.48f,-1.18f,1.47f,2.88f,-.34f,-2.11f};
        float turn=g_thread.anchorHeadingRad()+cuts[shot%6]+(angle==1?-.65f:angle==2?.65f:0.f);
        float arm=close?.82f:(distance==1?3.2f:distance==2?1.38f:2.35f);
        const float motion=s.handheld*.00016f;
        turn+=motion*std::sin(2.27f*time);
        Vector3 direction{std::sin(turn),-std::cos(turn),
            (shot%3==1?.28f:.09f)+motion*std::cos(3.11f*time)};
        auto at=[&](float d) {
            return Vector3{aim.x+d*direction.x,aim.y+d*direction.y,aim.z+d*direction.z};
        };
        if (s.avoid && s.hasRay && time>=probeAt) {
            probeAt=time+.35f;
            const int probe=nat::startSyncLosProbe(aim,at(arm),1|16);
            bool hit=false;
            Vector3 point{},normal{};
            Entity obstacle{};
            if (probe>0 && nat::getShapeTestResult(probe,hit,point,normal,obstacle)==2) {
                const float limit=studioRange(aim,point)/studioRange(aim,at(1.f));
                if (!hit) radius=99;
                else if (std::isfinite(limit)) radius=std::max(.14f,limit-.12f);
            }
        }
        if (s.avoid && s.hasRay) arm=std::min(arm,radius);
        if (std::isfinite(aim.x+aim.y+aim.z+turn))
            g_freeCam.setLookAt(at(arm),aim,close?40.f:shot%3==2?49.f:55.f);
    }
};
static void tickStudioCamera(float dt,Vector3 center) {
    static DirectorVisit director;
    auto& s=g_studio;
    if (!s.serial || !g_thread.isActive() || !g_freeCam.isActive() ||
        (g_commission.ticket && !g_commission.playable)) return;
    if (s.lens==studio::Lens::Director) director.frame(s,center,dt);
    else if (s.lens==studio::Lens::FirstPerson) {
        Vector3 pos{},forward{};
        if (studioEyes(s.pov,pos,&forward)) {
            Vector3 eye{pos.x+.11f*forward.x,pos.y+.11f*forward.y,pos.z+.11f*forward.z};
            g_freeCam.setLookAt(eye,{pos.x+forward.x,pos.y+forward.y,pos.z+forward.z},s.fov);
        }
    }
    if (!s.hasDepth) return;
    const bool active=s.dof && (s.lens!=studio::Lens::Director || s.directorFocus);
    const int count=int(g_thread.actors().size());
    float distance=s.depth*.01f;
    if (active && s.focus!=count+1) {
        Vector3 aim=center;
        aim.z+=.86f;
        if (s.focus>0) studioEyes(s.focus-1,aim);
        distance=std::max(.15f,studioRange(g_freeCam.getCamPos(),aim));
    }
    if (!g_freeCam.focusPlane(distance,active?s.strength*.01f:0.f)) {
        s.hasDepth=s.dof=false;
        g_viewDirty=true;
    }
}

static void drawStudioLights(Vector3 center) {
    if (!g_thread.isActive() || !g_studio.serial || !g_studio.lighting ||
        (g_commission.ticket && !g_commission.playable)) return;
    const auto eye=g_freeCam.isActive()?g_freeCam.getCamPos():nat::getFinalRenderedCamCoord();
    auto light=[](Vector3 p,studio::Color color,float range,float intensity) {
        if (!nat::drawLightWithRange(p,color.r,color.g,color.b,range,intensity)) {
            g_studio.palette=0;
            g_studio.lighting=false;
        }
    };
    if (g_studio.lit()) g_studio.render(center,eye,light);
    else {
        static uint64_t scene{},next{};
        static bool dim{};
        const auto now=GetTickCount64();
        if (g_studio.rig.mode==1 && (scene!=g_studio.serial || now>=next)) {
            scene=g_studio.serial; next=now+1000;
            dim=!g_thread.actors().empty() && nat::studioDim(g_thread.actors().front().ped);
        }
        g_studio.illuminate(center,eye,dim,light,[](int index,Vector3& p){return studioEyes(index,p);});
    }
}
