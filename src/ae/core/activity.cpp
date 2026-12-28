#include "posture.hpp"
#include <algorithm>
#include <tuple>

namespace ae::pose {
namespace {
using A=Activity;
using Text=std::string_view;

bool is(Text s,std::initializer_list<Text> names) {
    return std::find(names.begin(),names.end(),s)!=names.end();
}

// A pack can call the same gesture by an alias. These names are normalized
// for the menu only. IDs, timing, tag order and actor assignments stay intact.
Text canonical(Text s) {
    if (is(s,{"kiss","kissing"})) return "kiss";
    if (is(s,{"hug","hugging","cuddling","cuddle","embrace"})) return "hug";
    if (is(s,{"caressing","caress"})) return "caress";
    if (is(s,{"holdhands","holdinghands","holdhand"})) return "holdinghand";
    if (is(s,{"holdhips","holdinghips","holdhip","holdingwaist"})) return "holdinghip";
    if (is(s,{"holdlegs","holdinglegs","holdleg"})) return "holdingleg";
    if (is(s,{"holdthigh","holdingthighs"})) return "holdingthigh";
    if (s=="holdbody") return "holdingbody";
    if (s=="holdhead") return "holdinghead";
    if (s=="strokinghead" || s=="caressinghead") return "pattinghead";
    if (s=="touchingface") return "holdingface";
    if (s=="leglock") return "leglocking";
    if (s=="spank") return "spanking";
    return s;
}

struct Rule {
    A family;
    int rank;
};
Rule classify(const Motion& motion) {
    const auto s=canonical(motion.action);
    if (s=="vaginalsex" || s=="vaginal") return {A::vaginal,90};
    if (s=="analsex" || s=="anal") return {A::anal,90};
    if (is(s,{"blowjob","oraljob","fellatio","cunnilingus","anilingus","rimjob","anallicking",
              "lickingvagina","vulvalicking","vulvallicking","lickingpenis","penilelicking",
              "lickingtesticles","deepthroat","deepthroating","oralsex"})) return {A::oral,80};
    if (is(s,{"handjob","fingering","vaginalfingering","vaginafingering","analfingering",
              "rubbingclitoris","vaginalfisting","analfisting","manualstimulation"})) return {A::manual,70};
    if (is(s,{"masturbation","femalemasturbation","malemasturbation"})) return {A::self,60};
    if (is(s,{"vaginaltoying","analtoying","oraltoying"})) return {A::toys,75};
    if (is(s,{"boobjob","thighjob","footjob","buttjob","tailjob","tribbing",
              "vulvalrubbing","breastslide","rubbingpenisagainstface"}) ||
        s.starts_with("grinding")) return {A::contact,65};
    if (s=="facial" || s.starts_with("cumon")) return {A::finish,95};
    if (s=="kiss" || s=="frenchkissing" || s.starts_with("kissing")) return {A::kiss,50};
    if (s=="hug") return {A::hug,40};
    if (s=="caress" || s=="teasing" || s=="massage") return {A::caress,30};
    if (s.starts_with("holding") || s.starts_with("patting") || s.starts_with("touching") ||
        s.starts_with("stroking") || s.starts_with("groping") ||
        is(s,{"pullinghair","leglocking","lickingear","lickingnipple","lickingnipples","suckingnipple",
              "suckingnipples","oralfingering","fingeringmouth","ticklingfeet","spanking",
              "breastslapping","lookingatpartner","eyecontact"})) return {A::caress,10};
    // Unknown identifiers retain their exact identity. Only unambiguous
    // semantics supplied by the action definition may suggest a family.
    switch (motion.tagged) {
        case A::vaginal: case A::anal: return {motion.tagged,90};
        case A::oral: return {A::oral,80};
        case A::toys: return {A::toys,75};
        case A::manual: return {A::manual,70};
        case A::contact: return {A::contact,65};
        case A::finish: return {A::finish,95};
        case A::caress: return {A::caress,10};
        default: return {A::other,20};
    }
}
}

Activity fromTags(const std::vector<std::string>& tags) {
    auto has=[&](Text key){return std::find(tags.begin(),tags.end(),key)!=tags.end();};
    if (has("cumshot")) return A::finish;
    if (has("toying")) return A::toys;
    if (has("fingering") || has("fisting")) return A::manual;
    if (has("intercourse") && has("analpenetration")!=has("vaginalpenetration"))
        return has("analpenetration")?A::anal:A::vaginal;
    if (has("oral") || has("fellatio") || has("cunnilingus") || has("anilingus")) return A::oral;
    if (has("grinding")) return A::contact;
    if (has("holding") || has("groping")) return A::caress;
    return A::other;
}

Activity activity(const Motion& motion) { return classify(motion).family; }

bool precedes(const Motion& candidate,const Motion& current) {
    auto priority=[](const Motion& m) {
        const auto rule=classify(m);
        return std::tuple{-rule.rank,rule.family};
    };
    const auto a=priority(candidate),b=priority(current);
    return a!=b ? a<b : candidate<current;
}

Motion menuMotion(Motion motion) {
    const auto name=canonical(motion.action);
    if (name!=motion.action) motion.action=name;
    return motion;
}

namespace {
// The directed primary actions must be the same at both ends of an edge.
// Accessories may change together, e.g. a hand moves from hip to chin and
// the other actor stops holding the waist. Do not turn a tagged clip into
// an interactive control without a second playable destination.
struct Parts {
    std::set<Motion> main,details;
    bool read(const Offer& offer) {
        if (offer.actions.empty()) return false;
        const auto top=classify(*std::min_element(offer.actions.begin(),offer.actions.end(),precedes));
        for (auto m:offer.actions) {
            if (m.action.empty() || size_t(m.from)>=offer.slots.size() || size_t(m.to)>=offer.slots.size())
                return false;
            m=menuMotion(std::move(m));
            const auto rank=classify(m).rank;
            // A kiss or embrace can be either the main activity or a
            // variation of a stronger action. Independent acts stay fixed.
            const bool extra=rank==10 || (rank>=30 && rank<=50 && rank<top.rank);
            (extra?details:main).insert(std::move(m));
        }
        return true;
    }
};

bool sameMain(const std::set<Motion>& a,const std::set<Motion>& b) {
    if (a==b) return true;
    // An embrace may be tagged once or by both participants. A sole
    // opposite role or a different partner is never interchangeable.
    auto included=[](const auto& left,const auto& right) {
        for (const auto& m:left)
            if (!right.contains(m) && !(m.action=="hug" && right.contains({"hug",m.to,m.from}))) return false;
        return true;
    };
    return included(a,b) && included(b,a) && std::any_of(a.begin(),a.end(),[&](const auto& m){
        return m.action=="hug" && b.contains(m);
    });
}

bool hinted(Text hint,Text action) {
    // Use only a stable navigation key as a tie breaker. Never infer
    // eligibility, a participant, or a route from translated prose.
    if (!hint.starts_with("$ostim_nav_")) return false;
    hint.remove_prefix(11);
    if (action=="hug") return hint.starts_with("embrace") || hint.starts_with("hug_");
    if (action=="kiss") return hint.starts_with("kiss_");
    if (action=="pattinghead") return hint.starts_with("pat_head");
    if (action=="holdingthigh" && hint.starts_with("hold_leg")) return true;
    if (action.starts_with("holding")) return hint.starts_with("hold_") && hint.substr(5).starts_with(action.substr(7));
    if (action.starts_with("groping")) return hint.starts_with("grope_") && hint.substr(6).starts_with(action.substr(7));
    return false;
}

std::optional<Motion> difference(const std::set<Motion>& next,const std::set<Motion>& old,Text hint) {
    std::optional<Motion> selected;
    auto priority=[&](const Motion& m) {
        const auto& k=m.action;
        // Specific contact is more informative than a generic embrace.
        return std::tuple{!hinted(hint,k),k=="hug" || k=="holdingbody",k=="holdinghand",k,m.from,m.to};
    };
    for (const auto& m:next) {
        if (old.contains(m)) continue;
        if (!selected || priority(m)<priority(*selected)) selected=m;
    }
    return selected;
}
}

std::optional<Variation> variation(const Offer& from,const Offer& to,std::string_view hint) {
    if (from.key.pack.empty() || from.key.pack!=to.key.pack || from.key==to.key ||
        from.key.name.empty() || to.key.name.empty() || from.slots.empty() ||
        std::any_of(from.slots.begin(),from.slots.end(),[](auto p){return p.base==Base::unknown;}) ||
        from.slots!=to.slots || from.stage || to.stage) return {};
    Parts a,b;
    if (!a.read(from) || !b.read(to) || !sameMain(a.main,b.main) || a.details==b.details) return {};
    if (a.main.empty()) {
        // A contact-only clip needs an explicit gesture route between the
        // same two participants. Never pair unrelated clips by pose alone.
        if (from.slots.size()!=2 || !hint.starts_with("$ostim_nav_")) return {};
        for (const auto* actions:{&a.details,&b.details})
            for (const auto& m:*actions) if (m.from==m.to) return {};
    }
    // When the pack explicitly names an action retained on the new clip
    // (both hands on a hip, for instance), respect it before other changes.
    if (hint.find("_stop")==Text::npos)
        for (const auto& m:b.details)
            if (hinted(hint,m.action)) return Variation{m,false};
    if (auto m=difference(b.details,a.details,hint)) return Variation{*m,false};
    if (auto m=difference(a.details,b.details,hint)) return Variation{*m,true};
    return {};
}
}
