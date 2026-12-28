// Included in UiOverlay. Only the script fiber reads the bridge. The local
// menu never translates an axis to a VK_GAMEPAD_* key or a scene action.
private:
    ae::game::navigation::Settings pads_{};
    ae::game::navigation::StickInput stickInput_{};
    std::weak_ptr<const ae::game::SceneLayout> stickLayout_;
    uint64_t padRevision_{}, padVisit_{};

    void interruptPadLocked() {
        ++padRevision_;
        stickInput_.interrupt();
    }
    bool adjustPadLocked(int row,int direction) {
        if (!pads_.adjust(row,direction)) return false;
        interruptPadLocked();
        return true;
    }
    bool padOwnerLocked(uint64_t serial,uint64_t ticket) {
        if (!serial || serial!=view_.studio.serial || !view_.sceneActive || !view_.layout ||
            (panel_!=UiPanel::SCENE_MENU && panel_!=UiPanel::STUDIO_MENU) ||
            cleanView_ || rebindCapture_>=0 || isTextInputActive()) return false;
        // Usual UI lock order. Release the queue before moving the cursor.
        std::lock_guard<std::mutex> queue(cmdMtx_);
        return ownerTicket_==ticket && cmdQueue_.empty();
    }

public:
    ae::game::navigation::Settings getPads() const {
        std::lock_guard<std::mutex> lock(stateMtx_);
        return pads_;
    }

    void pollStudioStick(uint64_t serial,uint64_t ticket,uint64_t nowMs,bool allow) {
        namespace nav=ae::game::navigation;
        uint64_t revision{};
        nav::Owner source{};
        {
            std::lock_guard<std::mutex> lock(stateMtx_);
            if (padVisit_!=serial) {
                padVisit_=serial;
                pads_={};
                interruptPadLocked();
            }
            if (!allow || !pads_.stick || !padOwnerLocked(serial,ticket)) {
                interruptPadLocked();
                return;
            }
            if (stickLayout_.lock()!=view_.layout) {
                stickLayout_=view_.layout;
                interruptPadLocked();
            }
            revision=padRevision_;
            source={serial,ticket,int(panel_),view_.tools.section,view_.tools.tab};
        }

        // No host call while the overlay or command queue is locked.
        VhPad pad{};
        const bool connected=getPadState(&pad)!=0;
        const nav::Sample sample{pad.thumbLX,pad.thumbLY,pad.buttons,
                                 pad.leftTrigger,pad.rightTrigger,connected};
        std::lock_guard<std::mutex> lock(stateMtx_);
        if (revision!=padRevision_ || !padOwnerLocked(serial,ticket) ||
            stickLayout_.lock()!=view_.layout || int(panel_)!=source.panel ||
            view_.tools.section!=source.section || view_.tools.tab!=source.tab) {
            interruptPadLocked();
            return;
        }
        using D=nav::Direction;
        const D d=stickInput_.sample(source,pads_,sample,nowMs);
        if (d==D::None) return;
        if (panel_==UiPanel::SCENE_MENU) {
            // At an outer edge do not enter a subpanel, change speed, swap
            // roles or consume the Extra's physical left-button hold.
            view_.layout->move(cursor_,scroll_,int(d==D::Right)-int(d==D::Left),
                               int(d==D::Down)-int(d==D::Up));
        } else {
            handleToolsLocked(d==D::Up,d==D::Down,d==D::Left,d==D::Right,false,false);
        }
    }
