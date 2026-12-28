#ifndef AE_ONLYGRAM_H
#define AE_ONLYGRAM_H
/* Adult Enterprise 0.6 · Onlygram 1. ABI C x64, fibra de script.
   Negociar separadamente da ABI 2 de cenas no mesmo AE_MODULE.
   O handle vem de AeRuntime.open. Todos os ponteiros são emprestados até
   o retorno de present. UTF-8 terminado por NUL. Limites em bytes sem NUL.
   O cliente conserva mensagens, seleção e regras. Sem callbacks ou escrita no save. */
#include "runtime.h"
#ifdef __cplusplus
extern "C" {
#endif
#define AE_OG_ENTRY "AdultEnterpriseGetOnlygram"
#define AE_OG_MAJOR 1u
#define AE_OG_MAX_ROWS 32u
#define AE_OG_MAX_BUBBLES 4u
#define AE_OG_ICON_SIDE 96u
#define AE_OG_ICON_BYTES (96u * 96u * 4u)
enum AeOgChannel { AE_OG_WI=1, AE_OG_TMHT=2 };
enum AeOgFlags {
    AE_OG_UNREAD=1, AE_OG_LANGUAGE_KEY=2,
    /* O dono valida o acesso. QoS é independente da leitura da conversa. */
    AE_OG_UNLOCKED=4, AE_OG_SUSPEND=8,
    /* Extensões opcionais do WI. APP identifica páginas do QoS, pela grade
       ou por link, com UNLOCKED e sem balões. Na raiz use EXIT. NO_THREAD
       retira só a conversa da caixa (inclusive antes da primeira mensagem).
       PROGRESS exige APP e usa AeOgView.reserved para o percentual 0..100.
       Um AE anterior rejeita esses flags com AE2_INVALID. */
    AE_OG_APP=16, AE_OG_NO_THREAD=32, AE_OG_PROGRESS=64
};
enum AeOgRowFlags { AE_OG_BACK_ROW=1, AE_OG_MARKED=2, AE_OG_DISABLED=4 };
enum AeOgOrigin { AE_OG_INBOX=1, AE_OG_SHORTCUT=2 };
enum AeOgKind {
    AE_OG_NONE=0, AE_OG_OPEN=1, AE_OG_UP=2, AE_OG_DOWN=3, AE_OG_ACCEPT=4,
    AE_OG_BACK=5, AE_OG_LANGUAGE=6, AE_OG_CLOSED=7, AE_OG_LOST=8
};
enum AeOgExit { AE_OG_RETURN=1, AE_OG_EXIT=2 }; /* caixa ou grade do telefone */
enum AeOgState { AE_OG_VIEWING=1, AE_OG_RELEASING=2, AE_OG_PHONE_OPEN=4 };

#pragma pack(push,8)
typedef struct AeOgRow {
    uint32_t id, flags;              /* id estável, não zero e único na tela */
    const char *label, *detail;      /* 192, 192 */
} AeOgRow;
typedef struct AeOgBubble {
    uint32_t outgoing, reserved;     /* 0 recebida, 1 enviada */
    const char* text;                /* 1024 */
} AeOgBubble;
typedef struct AeOgShortcut {
    const char* label;               /* 64 */
    const uint8_t* rgba;             /* 96x96 RGBA8, revisão estável */
    uint32_t bytes, revision;        /* AE_OG_ICON_BYTES, revisão não zero */
} AeOgShortcut;
typedef struct AeOgView {
    uint32_t size, channel, language, flags;  /* AE_LANG_EN ou AE_LANG_PT */
    uint64_t generation, visit, page; /* visit do AE, page crescente do cliente */
    const char *name, *preview;       /* linha da caixa, 96 e 192 */
    const char *title, *subtitle, *body, *hint; /* 128, 192, 2048 e 96 */
    uint32_t selected, rowCount, bubbleCount, reserved; /* selected é ID ou 0 sem linhas */
    const AeOgRow* rows;
    const AeOgBubble* bubbles;
    const AeOgShortcut* shortcut;     /* nulo se desativado, exige AE_OG_UNLOCKED */
} AeOgView;
typedef struct AeOgEvent {
    uint64_t generation, visit, page, serial;
    uint32_t kind, origin, row, state; /* ID da linha exibida, máscara AeOgState */
} AeOgEvent;
typedef struct AeOnlygram {
    uint32_t major, size, version, reserved;
    /* Um present por quadro. Em repouso, visit=page=0 e só dados da caixa.
       OPEN traz visit e origin. Envie a tela a partir do próximo quadro com
       visit e page>=1. Incremente page ao mudar opções, tela ou seleção.
       Só consuma a ação se geração, visita, página e linha coincidirem.
       Cada evento tem serial único. LOST descarta a visita sem reabrir.
       SUSPEND suspende a seção. Ausência prolongada expira o registro. */
    int32_t (*present)(uint64_t handle,const AeOgView* view,AeOgEvent* event);
    /* Para voltar da raiz da seção use RETURN. Para sair para uma atividade,
       use EXIT. Mantenha a tela até CLOSED ou LOST. Para iniciar uma cena
       aguarde CLOSED e AE_OG_PHONE_OPEN desligado. Revalide o contexto. */
    int32_t (*leave)(uint64_t handle,uint64_t visit,uint64_t page,uint32_t mode);
    int32_t (*withdraw)(uint64_t handle); /* antes de close ou mudança de protagonista */
} AeOnlygram;
typedef int32_t (*AeOnlygramEntry)(uint32_t major,uint32_t bytes,AeOnlygram* out);
#pragma pack(pop)
#ifdef __cplusplus
}
static_assert(sizeof(AeOgView)==128 && sizeof(AeOgEvent)==48 && sizeof(AeOnlygram)==40);
static_assert(sizeof(AeOgRow)==24 && sizeof(AeOgBubble)==16 && sizeof(AeOgShortcut)==24);
#endif
#endif
