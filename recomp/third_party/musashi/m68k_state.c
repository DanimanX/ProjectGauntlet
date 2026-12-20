/* FireHearth: save/restore the 68000's state without the host pointers (callbacks and cycle
 * tables move between runs under ASLR), for save states. Not part of upstream Musashi. */
#include <stddef.h>
#include <string.h>
#include "m68kcpu.h"

unsigned int fh_m68k_state_size(void) { return (unsigned int)offsetof(m68ki_cpu_core, cyc_instruction); }
void fh_m68k_state_get(void *dst) { memcpy(dst, &m68ki_cpu, offsetof(m68ki_cpu_core, cyc_instruction)); }
void fh_m68k_state_set(const void *src) { memcpy(&m68ki_cpu, src, offsetof(m68ki_cpu_core, cyc_instruction)); }
