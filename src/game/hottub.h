#ifndef HOTTUB_H
#define HOTTUB_H

#include "../portable/port.h"

/* Generated from asm/HOTTUB.ASM. */

// HOTTUB.ASM
// asm: 	.bss	PRES,1
extern struct OBJ* PRES;
// asm: 	.bss	WATCHOBJ,1
extern struct OBJ* WATCHOBJ;
void HT_HOTTUB(struct OBJ* obj /*AR4*/);
void HT_RADAR(struct OBJ* obj /*AR4*/);
void HT_STAGENT(struct OBJ* obj /*AR4*/);

#endif /* HOTTUB_H */
