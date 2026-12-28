#ifndef AE_RUNTIME_H
#define AE_RUNTIME_H
/* Adult Enterprise 0.6.0, ABI C x64. Apenas na fibra cooperativa de script.
   Inicialize estruturas com zero. Os ponteiros de entrada valem só durante a chamada.
   Todas as distâncias estão em metros, ângulos em radianos e tempos em ms. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define AE_MODULE L"AdultEnterprise.asi"
#define AE_ENTRY "AdultEnterpriseGetApi"
#define AE_RUNTIME_MAJOR 2u
#define AE_RUNTIME_VERSION 0x000600u
#define AE_MAX_PIECES 96u
#define AE_MAX_STEPS 64u
#define AE_MAX_PLACES 32u
#define AE_MAX_OCCUPANTS 128u
#define AE_MAX_SURFACES 8u
#define AE_MAX_DONORS 32u
#define AE_MAX_ITEMS 512u
#define AE_LEASE_MS 12000u

enum AeResult {
    AE2_OK=0, AE2_LOADING=1, AE2_BUSY=2, AE2_INVALID=3, AE2_STALE=4,
    AE2_UNSUPPORTED=5, AE2_UNAVAILABLE=6, AE2_CONFLICT=7, AE2_FAILED=8
};
enum AeCapability {
    AE_CAP_WARDROBE=1, AE_CAP_GESTURES=2, AE_CAP_INTERACTIVE=4, AE_CAP_NATIVE=8,
    AE_CAP_RESERVATION=16, AE_CAP_DANCE_OBSERVER=32, AE_CAP_ALL=63
};
enum AeKind {
    AE_HUG=1, AE_KISS=2, AE_EXTRA=3, AE_POLE=4, AE_FLOOR=5, AE_SEATED=6
};
enum AeStage {
    AE_MISSING=0, AE_PENDING=1, AE_STARTING=2, AE_PLAYING=3, AE_CLOSING=4,
    AE_FINISHED=5, AE_INTERRUPTED=6, AE_HELD=7
};
enum AeReason {
    AE_NONE=0, AE_VOLUNTARY=1, AE_GESTURE_DONE=2, AE_CANCELLED=3, AE_ACTOR_LOST=4,
    AE_OCCUPIED=5, AE_CLIP_MISSING=6, AE_CLIENT_GONE=7, AE_AUTO_END=8,
    AE_WORLD_BLOCKED=9, AE_TIMEOUT=10, AE_RESTORE_FAILED=11, AE_NO_MATCH=12,
    /* Só em AE_INTERRUPTED após AE_HELD e AE_RELEASE da particular de prova.
       Dupla original solta, protagonista na origem, retorno do convidado por
       confirmar. Não concede avanço, crédito nem autorização de movimento. */
    AE_RETURN_UNVERIFIED=13
};
enum AeCommand {
    AE_CANCEL=1, AE_COMPLETE_GESTURE=2, AE_NEXT=3, AE_RELEASE=4, AE_ABANDON=5
};
enum AeSurfaceKind { AE_WALL=1, AE_BENCH=2, AE_CHAIR=3, AE_TABLE=4, AE_BED=5 };
enum AeLanguage { AE_LANG_AUTO=0, AE_LANG_EN=1, AE_LANG_PT=2 };
enum AeSignal {
    AE_CONFIRMED=1, AE_CLIMAX=2, AE_END_PRESSED=4, AE_STEP_CHANGED=8, AE_FOCUSED=16
};

#pragma pack(push,8)
typedef struct AeActor { uint64_t a, b, model; } AeActor;
typedef struct AePiece { uint64_t key; uint32_t variant, category; } AePiece;
typedef struct AePoint { float x,y,z; } AePoint;
typedef struct AePose { AePoint at; float yaw; } AePose;
typedef struct AeSurface { uint32_t kind; AePose surface; } AeSurface;
typedef struct AePlace {
    uint32_t id, roomKey;   /* id local não nulo, único mesmo se roomKey se repetir */
    AePose anchor;          /* raiz dos atores, separada do piso físico */
    float floorZ, cushionZ;
    float side, behind, ahead, guestStand, playerStand; /* limites locais da cabine */
    float reach;            /* raio da barra */
    uint32_t bounded;       /* 1 para restringir ao volume abaixo */
    AePoint low,high;
    uint32_t surfaceCount;
    AeSurface surfaces[AE_MAX_SURFACES];
} AePlace;
typedef struct AeHand { uint32_t wrist, arm; float right,forward,dz; } AeHand;
typedef struct AeStep {
    uint32_t dictionary, lead, partner; /* hashes JOAAT. partner=0 para 1P */
    float right,forward,dz,turn,partnerDz;
    uint32_t handCount;
    AeHand hands[2];
} AeStep;
typedef struct AeRequest {
    uint32_t size, kind;
    uint64_t requestId, generation, reuseTicket;
    AeActor player, guest; /* guest vazio em POLE e FLOOR */
    uint32_t placeCount, stepCount, occupantCount, holdAfterMs;
    const AePlace* places;
    const AeStep* steps;
    const AeActor* occupants; /* dispensáveis autorizados. Nunca inclui a dupla */
} AeRequest;
/* Extensão opcional. Defina request.size=sizeof(AeLocalizedRequest) e passe &request.
   O idioma só afeta as instruções desta atividade. O formato de 120 bytes continua válido. */
typedef struct AeLocalizedRequest {
    AeRequest request;
    uint32_t language, reserved;
} AeLocalizedRequest;
/* Extensão opcional do WI. Informe o tamanho completo em localized.request.size.
   Ambos os reserved ficam zerados. Apenas a dupla de missão no Jack of Hearts.
   A prova aceita SEATED e EXTRA. A avaliação aceita somente EXTRA. Não reutilizar
   reservas de atendimento comum. O provedor anterior recusa o novo tamanho. */
enum AeWiMission { AE_WI_TRIAL=1, AE_WI_REVIEW=2 };
typedef struct AeMissionRequest {
    AeLocalizedRequest localized;
    uint32_t mission, reserved;
} AeMissionRequest;
typedef struct AeHost {
    uint32_t size, version, capabilities, state; /* state = AeResult */
    uint64_t generation;
    uint32_t leaseMs, reserved;
} AeHost;
typedef struct AeStatus {
    uint64_t ticket, generation, requestId, activeMs;
    uint32_t stage, reason, signals, placeId, step, changes;
} AeStatus;
typedef struct AeOutfit {
    uint32_t expectedCount, wearCount, removeCount, reserved;
    const AePiece* expected; /* fotografia completa de read, conferida antes de mudar */
    const AePiece* wear;     /* peças já resolvidas e residentes */
    const uint32_t* remove;  /* itens específicos a retirar */
} AeOutfit;
typedef struct AeRuntime {
    uint32_t major, size, version, reserved;
    int32_t (*probe)(AeHost* out);
    int32_t (*open)(uint64_t generation, uint64_t* handle);
    int32_t (*close)(uint64_t handle);
    int32_t (*start)(uint64_t handle, const AeRequest* request, uint64_t* ticket);
    int32_t (*poll)(uint64_t handle, uint64_t ticket, AeStatus* out);
    int32_t (*command)(uint64_t handle, uint64_t ticket, uint32_t command);
    int32_t (*occupants)(uint64_t handle, uint64_t ticket, const AeActor* actors, uint32_t count);
    int32_t (*wardrobe)(uint64_t handle, const uint64_t* donorModels, uint32_t donorCount,
                        const uint32_t* items, uint32_t itemCount);
    /* read retorna contagem ou -1, prepare retorna -1/0/1. Demais funções usam AeResult. */
    int32_t (*read)(uint64_t handle, AeActor actor, AePiece* out, uint32_t capacity);
    int32_t (*prepare)(uint64_t handle, AePiece* piece);
    int32_t (*apply)(uint64_t handle, AeActor actor, const AeOutfit* outfit);
    int32_t (*dance)(uint64_t handle, AeActor player, uint32_t* playing);
} AeRuntime;
typedef int32_t (*AeRuntimeEntry)(uint32_t major, uint32_t bytes, AeRuntime* out);
#pragma pack(pop)
#ifdef __cplusplus
}
static_assert(sizeof(AeRuntime)==112 && sizeof(AeHost)==32 && sizeof(AeStatus)==56);
static_assert(sizeof(AeRequest)==120 && sizeof(AePiece)==16 && sizeof(AeActor)==24);
static_assert(sizeof(AeLocalizedRequest)==128);
static_assert(sizeof(AeMissionRequest)==136);
#endif
#endif
