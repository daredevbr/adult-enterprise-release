#pragma once
#include "ae/core/posture.hpp"

namespace ae::game {
inline const char* categoryLabel(pose::Activity group,bool pt) {
    using A=pose::Activity;
    switch (group) {
        case A::kiss: return pt?"Beijar":"Kiss";
        case A::hug: return pt?"Abraçar":"Hug";
        case A::other:
        case A::caress: return pt?"Acariciar":"Caress";
        case A::manual: return pt?"Masturbar":"Hand stimulation";
        case A::oral: return pt?"Sexo oral":"Oral sex";
        case A::vaginal: return pt?"Sexo vaginal":"Vaginal sex";
        case A::anal: return pt?"Sexo anal":"Anal sex";
        case A::self: return pt?"Masturbar-se":"Masturbate";
        case A::toys: return pt?"Brinquedos":"Toys";
        case A::contact: return pt?"Esfregar":"Rubbing";
        case A::finish: return pt?"Finalizar":"Finish";
    }
    return "";
}

// Only label an actual change on a verified route. Pack-specific verbs
// that we cannot name remain accessible through the normal scene list.
inline const char* interactionLabel(std::string_view action,bool pt) {
    struct Name { const char *key,*pt,*en; };
    static constexpr Name names[]{
        {"kiss","Beijar","Kiss"},{"hug","Abraçar","Hug"},{"caress","Acariciar","Caress"},
        {"holdinghand","Dar as mãos","Hold hands"},{"kissingneck","Beijar o pescoço","Kiss neck"},
        {"kissinghand","Beijar a mão","Kiss hand"},{"kissingcheek","Beijar o rosto","Kiss cheek"},
        {"holdinghip","Segurar o quadril","Hold hips"},{"holdingface","Segurar o rosto","Hold face"},
        {"holdinghead","Segurar a cabeça","Hold head"},{"holdingbody","Segurar o corpo","Hold body"},
        {"holdingleg","Segurar a perna","Hold leg"},{"holdingarm","Segurar o braço","Hold arm"},
        {"holdingthigh","Segurar a coxa","Hold thigh"},{"holdingneck","Segurar a nuca","Hold neck"},
        {"holdingchin","Segurar o queixo","Hold chin"},{"holdingfoot","Segurar o pé","Hold foot"},
        {"holdingshoulder","Segurar o ombro","Hold shoulder"},{"pattinghead","Acariciar a cabeça","Pat head"},
        {"gropingbreast","Acariciar os seios","Touch breasts"},{"gropingbutt","Acariciar a bunda","Touch butt"},
        {"pullinghair","Puxar o cabelo","Pull hair"},{"leglocking","Prender as pernas","Lock legs"},
        {"lookingatpartner","Olhar parceiro","Look at partner"},{"eyecontact","Trocar olhares","Eye contact"},
        {"spanking","Dar palmada","Spank"},{"lickingear","Lamber a orelha","Lick ear"},
        {"lickingnipples","Lamber os mamilos","Lick nipples"},{"suckingnipples","Sugar os mamilos","Suck nipples"}
    };
    for (const auto& n:names) if (action==n.key) return pt?n.pt:n.en;
    return nullptr;
}
}
