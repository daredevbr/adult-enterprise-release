// Display and input share the list built from the last published view.
// No game handles, file reads or mutable graph references enter this code.
enum class Tool { Info, Camera, Actor, Channel, Step, Wardrobe, Effect, Voice, Place, Pad, Bind, Capture, Hide, Back };
struct ToolRow {
    Tool kind{};
    int key{},index{};
    std::string label,value;
    bool action{};
};
struct ToolSheet {
    std::string title;
    std::vector<const char*> tabs;
    std::vector<ToolRow> rows;
};
static std::string toolValue(float n,int digits=1,const char* units="") {
    char tmp[64]{};
    std::snprintf(tmp,sizeof(tmp),"%.*f%s",digits,n,units);
    std::string result(tmp);
    if (listPt()) std::replace(result.begin(),result.end(),'.',',');
    return result;
}
static ToolSheet toolSheet(const UiViewState& st,const ae::game::navigation::Settings& pad) {
    namespace cam=ae::game::studio;
    namespace nav=ae::game::navigation;
    namespace keys=ae::game::bindings;
    namespace fx=ae::game::effects;
    namespace pos=ae::game::placement;
    using A=ae::runtime::EnsembleAction;
    const auto& t=st.tools;
    const auto& s=st.studio;
    const bool pt=st.choices?st.choices->portuguese:listPt();
    const auto tr2=[&](const char* br,const char* en){return pt?br:en;};
    const auto yes=[&](bool flag){return flag?tr2("Sim","On"):tr2("Não","Off");};
    auto count=std::clamp(st.actorCount,1,16);
    auto person=[&](int i)->std::string {
        if (st.choices && size_t(i)<st.choices->actors.size() && !st.choices->actors[i].name.empty())
            return st.choices->actors[i].name;
        return tr2("Pessoa ","Actor ")+std::to_string(i+1);
    };
    auto selection=std::clamp(t.actor,0,t.section==6?count:count-1);
    ToolSheet out;
    out.rows.reserve(17);
    auto line=[&](Tool kind,int key,std::string label,std::string value={},bool action=false,int index=0) {
        out.rows.push_back({kind,key,index,std::move(label),std::move(value),action});
    };
    auto actor=[&](){line(Tool::Actor,0,tr2("Pessoa","Actor"),person(selection));};
    if (t.section==5) {
        out.title=tr2("Câmera e luz","Camera and light");
        out.tabs={tr2("Câmera","Camera"),tr2("Foco","Focus"),tr2("Luz","Light"),tr2("Foto","Photo")};
        auto control=[&](int row,const char* name,std::string value={},bool action=false,int index=0) {
            line(Tool::Camera,row,name,std::move(value),action,index);
        };
        if (!t.tab) {
            const char* modes[]={"Normal",tr2("Livre","Free"),tr2("Diretor","Director"),tr2("1ª pessoa","First person")};
            control(cam::Mode,tr2("Modo de câmera","Camera mode"),modes[s.mode()]);
            if (s.mode()==1) {
                control(cam::Fov,tr2("Campo de visão","Field of view"),toolValue(s.fov,0,"°"));
                control(cam::OrbitSwitch,tr2("Órbita","Orbit"),yes(s.lens==cam::Lens::Orbit));
                if (s.lens==cam::Lens::Orbit)
                    control(cam::Subject,tr2("Enquadrar","Subject"),s.subject?person(s.subject-1):tr2("Centro","Center"));
            } else if (s.mode()==2) {
                control(cam::Cut,tr2("Intervalo de corte","Cut interval"),std::to_string(s.cut)+" s");
                control(cam::Handheld,tr2("Oscilação","Handheld motion"),std::to_string(s.handheld)+"%");
                if (s.hasRay) control(cam::Avoid,tr2("Evitar paredes","Avoid walls"),yes(s.avoid));
                control(cam::Closeup,tr2("Foco no clímax","Close-up at peak"),yes(s.closeup));
            } else if (s.mode()==3) {
                control(cam::PointOfView,tr2("Ponto de vista","Point of view"),person(s.pov));
                control(cam::Fov,tr2("Campo de visão","Field of view"),toolValue(s.fov,0,"°"));
            }
            if (s.mode()!=3) {
                const char* ranges[]={"Normal",tr2("Aberta","Wide"),tr2("Próxima","Close")};
                const char* sides[]={tr2("Central","Center"),tr2("À esquerda","Left"),tr2("À direita","Right")};
                control(cam::Distance,tr2("Distância","Distance"),ranges[s.distance]);
                control(cam::Angle,tr2("Enquadramento","Framing"),sides[s.angle]);
            }
            line(Tool::Capture,0,tr2("Pausar para foto","Pause for photo"),"J / Y",true);
            control(cam::Defaults,tr2("Restaurar câmera e luz","Reset camera and lights"),{},true);
        } else if (t.tab==1) {
            if (s.hasDepth) {
                control(cam::Focus,tr2("Desfocar o fundo","Depth of field"),yes(s.dof));
                if (s.dof) {
                    control(cam::FocusPower,tr2("Intensidade","Strength"),std::to_string(s.strength)+"%");
                    control(cam::DirectorFocus,tr2("Usar no modo Diretor","Use in Director mode"),yes(s.directorFocus));
                    control(cam::FocusActor,tr2("Alvo do foco","Focus target"),s.focus>count?"Manual":
                        s.focus?person(s.focus-1):tr2("Automático","Auto"));
                    if (s.focus>count) control(cam::FocusDepth,tr2("Distância","Distance"),toolValue(s.depth*.01f,2," m"));
                }
            }
            if (s.mode()) {
                control(cam::Roll,tr2("Girar câmera","Roll"),toolValue(s.roll,0,"°"));
                control(cam::RollStep,tr2("Passo","Step"),std::to_string(s.step)+"°");
                control(cam::Level,tr2("Nivelar câmera","Level camera"),{},true);
            } else line(Tool::Info,0,tr2("Selecione uma câmera para girá-la","Choose a camera to adjust roll"));
        } else if (t.tab==2) {
            if (!s.lighting) line(Tool::Info,0,tr2("Iluminação indisponível","Lighting unavailable"));
            else {
                const int i=std::clamp(t.channel,0,3);
                const auto& lamp=s.rig.lamps[i];
                const char* colors[]={tr2("Neutra","Neutral"),tr2("Pôr do sol","Sunset"),"Neon",tr2("Luar","Moonlight"),tr2("Vela","Candle")};
                const char* modes[]={tr2("Desligada","Off"),tr2("Automática","Auto"),tr2("Sempre","Always")};
                auto light=[&](int key,const char* label,std::string value){control(key,label,std::move(value),false,i);};
                line(Tool::Channel,0,tr2("Fonte de luz","Light source"),i?tr2("Luz ","Light ")+std::to_string(i):tr2("Geral","Main"));
                if (!i) light(cam::LightMode,tr2("Iluminação geral","Lighting"),modes[s.rig.mode]);
                else light(cam::ExtraLight,tr2("Ativar luz","Enable light"),yes(lamp.enabled));
                if (i?lamp.enabled:s.rig.mode!=0) {
                    light(cam::LightColor,tr2("Cor","Color"),colors[lamp.color]);
                    light(cam::LightPower,tr2("Intensidade","Intensity"),toolValue(lamp.power*.01f,2,"x"));
                    light(cam::LightRange,tr2("Alcance","Range"),toolValue(lamp.range*.1f,1," m"));
                    if (!i) {
                        light(cam::Rim,tr2("Contraluz","Rim light"),toolValue(s.rig.rim*.01f,2,"x"));
                        light(cam::Fill,tr2("Preenchimento central","Fill light"),yes(s.rig.fill));
                    } else light(cam::LightAnchor,tr2("Origem","Source"),lamp.origin>1?person(lamp.origin-2):
                        lamp.origin?tr2("Centro","Center"):tr2("Câmera","Camera"));
                }
                control(cam::ResetLights,tr2("Restaurar todas as luzes","Reset all lights"),{},true);
            }
        } else {
            control(cam::Pause,s.paused?tr2("Retomar cena","Resume scene"):tr2("Pausar para foto","Pause for photo"),"J / Y",true);
            if (s.paused) {
                control(cam::Frame,tr2("Tempo relativo","Relative time"),toolValue(s.frames*.05f,2," s"));
                control(cam::FrameOrigin,tr2("Zerar tempo","Reset time"),{},true);
            }
            line(Tool::Hide,0,tr2("Ver sem menu","Hide menu"),"H",true);
            actor();
            const char* faces[]={tr2("Automática","Auto"),tr2("Neutra","Neutral"),tr2("Prazer","Pleasure"),
                tr2("Intensa","Intense"),tr2("Clímax","Climax"),tr2("Êxtase","Ecstasy"),tr2("Pós-orgasmo","Afterglow"),
                tr2("Beijo","Kiss"),tr2("Boca aberta","Open mouth"),tr2("Timidez","Shy"),tr2("Sorriso","Smile")};
            control(cam::Expression,tr2("Expressão","Expression"),faces[s.expression(selection)],false,selection);
            control(cam::ClearExpression,tr2("Restaurar expressões","Clear expressions"),{},true);
        }
    } else if (t.section==1) {
        out.title=tr2("Figurino","Wardrobe");
        out.tabs={tr2("Etapas","Stages"),tr2("Peças","Pieces"),tr2("Conjuntos","Outfits")};
        actor();
        if (size_t(selection)>=st.outfits.size() || !st.outfits[selection].available)
            line(Tool::Info,0,tr2("Figurino indisponível","Wardrobe unavailable"));
        else {
            const auto& w=st.outfits[selection];
            auto piece=[&](A kind,int index,std::string label,std::string status={}) {
                line(Tool::Wardrobe,int(kind),std::move(label),std::move(status),true,index);
            };
            const char* stages[]={tr2("Roupa completa","Full outfit"),tr2("Sem casaco e acessórios","No coat or accessories"),
                tr2("Só roupa íntima","Underwear only"),tr2("Sem peças","No garments")};
            const auto current=[&](uint16_t mask) {
                return (mask&(w.present|w.removed))==w.removed?tr2("Atual","Current"):"";
            };
            if (!t.tab) {
                for (int i=0;i<4;++i) piece(A::Stage,i,stages[i],current(ae::runtime::ensembleStages[i]));
            } else if (t.tab==1) {
                const char* names[]={tr2("Óculos","Glasses"),tr2("Casaco","Coat"),tr2("Luvas","Gloves"),tr2("Cinto","Belt"),
                    tr2("Camisa","Top"),tr2("Parte de baixo","Bottom"),tr2("Calçados","Shoes"),
                    tr2("Íntima superior","Upper underwear"),tr2("Íntima inferior","Lower underwear"),
                    tr2("Meias","Socks")};
                // Preserve the original underwear indices in commands and saved sets.
                for (int i:{0,1,2,3,4,5,6,9,7,8}) if ((w.present|w.removed)&(1<<i))
                    piece(A::Toggle,i,names[i],w.removed&(1<<i)?tr2("Repor","Put on"):tr2("Retirar","Take off"));
            } else {
                const char* presets[]={stages[1],tr2("Sem camisa e calçados","No top or shoes"),
                    tr2("Retirar a parte de cima","Upper layers off"),tr2("Retirar a parte de baixo","Lower layers off"),stages[2],stages[3]};
                for (int i=0;i<6;++i) piece(A::Preset,i,presets[i],current(ae::runtime::ensemblePresets[i]));
                bool freeSlot=false;
                for (int i=0;i<6;++i) if (!(w.used&(1<<i)) && !freeSlot) {
                    piece(A::Save,i,tr2("Guardar conjunto atual","Save this outfit"),tr2("Nesta cena","This scene"));
                    freeSlot=true;
                }
                for (int i=0;i<6;++i) if (w.used&(1<<i)) {
                    piece(A::Recall,i,tr2("Conjunto ","Outfit ")+std::to_string(i+1),current(w.saved[i]));
                    piece(A::Erase,i,tr2("Esquecer conjunto ","Forget outfit ")+std::to_string(i+1));
                }
            }
        }
    } else if (t.section==6) {
        out.title=tr2("Alinhamento","Alignment");
        const int i=selection,j=std::clamp(t.step,0,5);
        const auto& p=st.placement;
        const auto& d=p.target[i];
        line(Tool::Actor,0,tr2("Ajustar","Adjust"),i?person(i-1):tr2("Grupo","Group"));
        line(Tool::Step,0,tr2("Distância e giro","Move and turn"),
             toolValue(pos::strides[j],1," cm")+" · "+toolValue(pos::turns[j],0,"°"));
        auto change=[&](pos::Axis key,const char* label,std::string value={}) {
            line(Tool::Place,int(key),label,std::move(value),key>=pos::Axis::Reset,i);
        };
        change(pos::Axis::X,tr2("Esquerda / direita","Left / right"),toolValue(d.x,1," cm"));
        change(pos::Axis::Y,tr2("Recuar / avançar","Back / forward"),toolValue(d.y,1," cm"));
        change(pos::Axis::Z,tr2("Descer / subir","Down / up"),toolValue(d.z,1," cm"));
        change(pos::Axis::Angle,tr2("Girar","Turn"),toolValue(d.rotation,0,"°"));
        if (p.canScale[i]) change(pos::Axis::Scale,tr2("Escala","Scale"),toolValue(d.scale,1,"%"));
        if (p.canBend[i]) change(pos::Axis::Bend,tr2("Curvatura","Bend"),std::to_string(d.bend));
        change(pos::Axis::Reset,tr2("Zerar ajuste","Clear adjustment"));
        change(pos::Axis::Save,tr2("Guardar ajuste nesta cena","Save for this scene"));
        if (p.used[i]) change(pos::Axis::Recall,tr2("Reaplicar ajuste","Reapply adjustment"));
    } else if (t.section==14) {
        out.title=tr2("Efeitos","Effects");
        out.tabs={tr2("Corpo","Body"),tr2("Pele","Skin"),tr2("Orgasmo","Orgasm"),
                  tr2("Som e rosto","Sound/face"),tr2("Vozes","Voices")};
        if (t.tab==4) {
            const auto& voices=st.voices;
            line(Tool::Actor,0,tr2("Participante","Participant"),person(selection));
            // A temporarily unbound person keeps the same row positions. Never
            // substitute a different cast member or dispatch from an invalid row.
            const auto* member=t.actor==selection && size_t(selection)<voices.cast.size()
                              ? &voices.cast[selection] : nullptr;
            const bool valid=member && member->valid;
            const auto kind=valid?Tool::Voice:Tool::Info;
            const auto unavailable=tr2("Indisponível","Unavailable");
            const std::string pack=!valid?unavailable:
                member->pack.empty() || member->pack=="default"?tr2("Padrão","Default"):
                member->pack=="random"?tr2("Aleatório","Random"):member->pack;
            const std::string volume=!valid?unavailable:member->volume<0?tr2("Geral","Master"):
                std::to_string(member->volume)+"%";
            line(kind,0,tr2("Pacote","Pack"),pack);
            line(kind,1,tr2("Volume","Volume"),volume);
            line(Tool::Voice,2,tr2("Sincronia labial","Lip sync"),yes(voices.enabled),true);
            if (voices.enabled)
                line(Tool::Voice,3,tr2("Intensidade","Strength"),std::to_string(voices.strength)+"%");
            line(Tool::Voice,4,tr2("Restaurar vozes","Reset voices"),{},true);
        } else {
            for (int i=0;i<fx::Count;++i) if ((st.effects.page(i)==t.tab || i==fx::Reset) && st.effects.visible(i))
                line(Tool::Effect,i,st.effects.label(i,pt),st.effects.value(i,pt),i==fx::Reset || st.effects.toggle(i));
        }
    } else {
        out.title=tr2("Atalhos e controle","Controls");
        out.tabs={tr2("Atalhos","Shortcuts"),tr2("Controle","Controller"),tr2("Botões","Buttons")};
        if (!t.tab) {
            auto hint=[&](const char* label,std::string binding){line(Tool::Info,0,label,std::move(binding));};
            hint(tr2("Navegar","Navigate"),tr2("Setas · Direcional","Arrows · D-pad"));
            hint(tr2("Escolher","Select"),"Enter · A");
            hint(tr2("Voltar","Back"),"Esc · B");
            hint(tr2("Encerrar cena","End scene"),st.keyHints.endScene+" · "+st.bindings.value(keys::End,pt));
            hint(tr2("Favoritar","Favorite"),"F · X");
            hint(tr2("Pausar para foto","Pause for photo"),"J · Y");
            hint(tr2("Etapa, velocidade ou aba","Part, speed or tab"),"Q / E · LB / RB");
            hint(tr2("Velocidade","Speed"),st.keyHints.speedDown+" / "+st.keyHints.speedUp+
                 " · "+st.bindings.value(keys::Speed,pt));
            hint(tr2("Tempo na foto","Photo time"),", / . · LT / RT");
            hint(tr2("Câmera e luz","Camera and light"),"C");
            hint(tr2("Figurino","Wardrobe"),"I");
            hint(tr2("Alinhamento","Alignment"),"/");
            hint(tr2("Automático","Auto"),"L");
            hint(tr2("Ocultar","Hide"),"H");
            hint(tr2("Controles","Controls"),"?");
        } else if (t.tab==1) {
            for (int i=0;i<nav::Count;++i) if (pad.visible(i))
                line(Tool::Pad,i,pad.label(i,pt),pad.value(i,pt),i==nav::Reset || pad.toggle(i));
        } else {
            for (int i=keys::End;i<keys::Count;++i)
                line(Tool::Bind,i,st.bindings.label(i,pt),st.bindings.value(i,pt),i==keys::Reset);
        }
    }
    line(Tool::Back,0,tr2("Voltar","Back"),"Esc / B",true);
    return out;
}
