#ifndef AE_PAIR_DANCE_H
#define AE_PAIR_DANCE_H
#include <ae/runtime.h>
/* Extensão opcional da ABI 2. Consultar os três bits antes de oferecer.
   AE_CAP_ALL continua sendo a máscara obrigatória original de 63.
   O pedido usa AeRequest ou AeLocalizedRequest e uma única pista com
   roomKey, limites, anchor e floorZ medidos. Dois atores no local, sem
   superfícies, cabine, reutilização, espera, ocupantes ou passos do cliente.
   O provedor escolhe as trilhas. Sem suporte, omitir somente esta oferta. */
#define AE_PAIR_DANCE 7u
#define AE_CAP_PAIR_DANCE 64u
#define AE_PAIR_DANCE_REQUIRED (AE_CAP_PAIR_DANCE | AE_CAP_NATIVE | AE_CAP_RESERVATION)
#endif
