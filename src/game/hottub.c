
#include "hottub.h"
#include "backgrnd.h"
#include "../portable/machine.h"
#include "cmos.h"
#include "globals.h"
#include "macs.h"
#include "objects.h"
#include "mproc.h"
#include "obj.h"
#include "pall.h"
#include "sndtab.h"
#include "sys.h"
#include "sysid.h"
#include "text.h"
#include "vunit.h"

/*
 * Source module: asm/HOTTUB.ASM
 */

void HOTTUB_SCENE(PROC* p);
static void HOTTUB_WATERVOL(PROC* p);
static void PREZSPEAK(PROC* p);
static void START_ANIMATIONS(void);
static void HT_HUNGH(OBJ* obj /*AR4*/);
static void HT_RUT(OBJ* obj /*AR4*/);
static void HT_HILLY(OBJ* obj /*AR4*/);
static void HT_GIRL(OBJ* obj /*AR4*/);
void HT_HOTTUB(OBJ* obj /*AR4*/);
void HT_RADAR(OBJ* obj /*AR4*/);
void HT_STAGENT(OBJ* obj /*AR4*/);
static void PLAINANI_PROC(PROC* p);
static void AGENTANI_PROC(PROC* p);
static void POLITICAL_CARTOON_NOTICE(PROC* p);
static void POLTXT(const char* string /*AR2*/, int ticks /*RC*/);
void CROWD_IT(void);
void BABE_TROPHY(PROC* p);
static void BABE_IBO(PROC* p);
static void BABE_ANI(PROC* p);
void BABE_WAVEFLAG(PROC* p);

#define ANI_HOTTUBI ANI_HOTTUB
#define HILLANII HILLANI
#define GIRLANII GIRLANI
#define ANI_RADARI ANI_RADAR
#define ANI_STAGI ANI_STAG

#define HUNGH_ANISI HUNGH_ANIS
#define RUT_ANISI RUT_ANIS

static int BABE_TROPHY_SCRIPT[7];
static int ANI_HOTTUB[7];
static int HILLANI[7];
static int GIRLANI[7];
static int ANI_RADAR[10];
static int ANI_STAG[6];

/* asm: 	.bss	PRES,1 */
OBJ* PRES;
/* asm: i?	.float	0.0001 (MPYFL in HOTTUB_WATERVOL) */
static const c3x_f32_t WATERVOL_SCALE = C3X_F32_INIT(0.0001);

/* asm: BABA1	SPTR	"THE PRESIDENT OF" */
static const char BABA1[] = "THE PRESIDENT OF";
/* asm: BABA2	SPTR	"THE UNITED STATES" */
static const char BABA2[] = "THE UNITED STATES";

/*
 *----------------------------------------------------------------------------
 *
 *
 *JSRPed from BONUS SCREEN
 *
 */
void HOTTUB_SCENE(PROC* p) {
    tSHADOW_TEXT text;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        MAME_ASSERT_ORDERING("HOTTUB_SCENE");
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    case 4:
        goto PROC_RESUME_4;
    case 5:
        goto PROC_RESUME_5;
    case 6:
        goto PROC_RESUME_6;
    case 7:
        goto PROC_RESUME_7;
    case 8:
        goto PROC_RESUME_8;
    }

    // asm 000089A2: 	LDI	1,R0
    // asm 000089A3: 	STI	R0,@DO_FOLDFLAG		;whoosh the text away
    DO_FOLDFLAG = 1; // ;whoosh the text away
    // asm 000089A4: 	CLRI	R0
    // asm 000089A5: 	STI	R0,@NOAERASE
    NOAERASE = 0;
    // asm 000089A6: 	LDI	@_MODE,R0
    // asm 000089A7: 	OR	MINFIN|MWATER,R0
    // asm 000089A8: 	STI	R0,@_MODE
    _MODE |= MINFIN | MWATER;
    // asm 000089A9: 	FLOAT	0,R0
    // asm 000089AA: 	STF	R0,@INFIN_CORRECT
    INFIN_CORRECT = C3X_STF_INT(0);
    // asm 000089AB: 	CALL	OBJ_INIT
    OBJ_INIT();
    // asm 000089AC: 	LDI	@CAMERAPOSI,AR6
    // asm 000089AD: 	FLOAT	-600,R0		;-100
    // asm 000089AE: 	STF	R0,*+AR6(Y)
    _CAMERAPOS.Y = C3X_STF_INT(-600); // ;-100
    // asm 000089AF: 	CLRF	R0
    // asm 000089B0: 	STF	R0,*+AR6(X)
    _CAMERAPOS.X = C3X_STF_IMM(0);
    // asm 000089B1: 	FLOAT	-12000,R0
    // asm 000089B2: 	STF	R0,*+AR6(Z)
    _CAMERAPOS.Z = C3X_STF_INT(-12000);
    // asm 000089B3: 	LDF	0,R2
    // asm 000089B4: 	LDP	@_CAMERARAD
    // asm 000089B5: 	STF	R2,@_CAMERARAD+Y
    _CAMERARAD.Y = C3X_STF_IMM(0);
    // asm 000089B6: 	SETDP
    // asm 000089B7: 	LDI	@CAMERAMATRIXI,AR2
    // asm 000089B8: 	CALL	FIND_YMATRIX
    FIND_YMATRIX(&_CAMERAMATRIX, C3X_IMM_F32(0));
    // asm 000089B9: 	LDL	dc_PALETTES,AR2
    // asm 000089BA: 	CALL	dealloc_section
    dealloc_section(dc_PALETTES);
    // asm 000089BB: 	LDL	dc_shared_PALETTES,AR2
    // asm 000089BC: 	CALL	alloc_section
    alloc_section(dc_shared_PALETTES);
    // asm 000089BD: 	LDL	finale_PALETTES,AR2
    // asm 000089BE: 	CALL	alloc_section
    alloc_section(finale_PALETTES);
    // asm 000089BF: 	FIFO_CLRP	R0		;IS THE FIFO CLEAR
    // asm 000089C4: 	DMA_WT		R0
    // asm 000089C9: 	CALL	FIFO_RESET
    FIFO_RESET();
    // asm 000089CA: 	LDI	1,R0
    // asm 000089CB: 	STI	R0,@HARD_SECTION_LOAD
    HARD_SECTION_LOAD = 1;
    // asm 000089CC: 	LDL	_SECdc_shared,AR2
    // asm 000089CD: 	CALL	LOAD_SECTION_REQ
    LOAD_SECTION_REQ(&SECdc_shared);
    // asm 000089CE: 	LDI	1,R0
    // asm 000089CF: 	STI	R0,@HARD_SECTION_LOAD
    HARD_SECTION_LOAD = 1;
    // asm 000089D0: 	LDL	_SECfinale,AR2
    // asm 000089D1: 	CALL	LOAD_SECTION_REQ
    LOAD_SECTION_REQ(&SECfinale_HOTTUB);
    // asm 000089D2: 	LDL	_SECdc_shared,AR2
    // asm 000089D3: 	CALL	LOAD_SECTION_REQ
    LOAD_SECTION_REQ(&SECdc_shared);
    // asm 000089D4: 	LDI	@_MODE,R0
    // asm 000089D5: 	ANDN	MINFIN|MWATER,R0
    // asm 000089D6: 	STI	R0,@_MODE
    _MODE &= ~(MINFIN | MWATER);
    // asm 000089D7: 	SOND1	LOWCOUNTRY
    SOND1(LOWCOUNTRY);
    // asm 000089D9: 	SOND1	THEPRES		;"Ladies and gentlemen...
    SOND1(THEPRES); // ;"Ladies and gentlemen...
    // asm 000089DB: 	LDL	preseal2,AR2
    // asm 000089DC: 	CLRI	R2
    // asm 000089DD: 	LDI	-30,R3
    // asm 000089DE: 	LDI	368,RC
    // asm 000089DF: 	CALL	OBJ_QMAKE
    PRES = OBJ_QMAKE(ROM_PTR(preseal2_ROM), 0, -30, 368);
    // asm 000089E0: 	ORM	O_NOUNIV|O_POSTER|O_NOUROT,*+AR0(OFLAGS)
    PRES->flags |= O_NOUNIV | O_POSTER | O_NOUROT;
    // asm 000089E3: 	LDI	AR0,AR2
    // asm 000089E4: 	STI	AR2,@PRES
    // asm 000089E5: 	CALL	OBJ_INSERTP
    OBJ_INSERTP(PRES);
    // asm 000089E6: 	LDI	@BABA1,AR2
    // asm 000089E7: 	FLOAT	256,R2
    // asm 000089E8: 	FLOAT	270,R3
    // asm 000089E9: 	LDI	46,RC
    // asm 000089EA: 	CALL	TEXT_ADDDS
    text = TEXT_ADDDS(BABA1, C3X_FROM_INT(256), C3X_FROM_INT(270), 46);
    // asm 000089EB: 	ORM	TXT_CENTER,*+AR0(TEXT_COLOR)
    text.front->color |= TXT_CENTER;
    // asm 000089EE: 	ORM	TXT_CENTER,*+AR1(TEXT_COLOR)
    text.shadow->color |= TXT_CENTER;
    // asm 000089F1: 	LDI	@BABA2,AR2
    // asm 000089F2: 	FLOAT	256,R2
    // asm 000089F3: 	FLOAT	300,R3
    // asm 000089F4: 	LDI	46,RC
    // asm 000089F5: 	CALL	TEXT_ADDDS
    text = TEXT_ADDDS(BABA2, C3X_FROM_INT(256), C3X_FROM_INT(300), 46);
    // asm 000089F6: 	ORM	TXT_CENTER,*+AR0(TEXT_COLOR)
    text.front->color |= TXT_CENTER;
    // asm 000089F9: 	ORM	TXT_CENTER,*+AR1(TEXT_COLOR)
    text.shadow->color |= TXT_CENTER;
    // asm 000089FC: 	CREATE	POLITICAL_CARTOON_NOTICE,1234h
    CREATE(POLITICAL_CARTOON_NOTICE, 0x1234, &(PROC_CONTEXT){ 0 });
    // asm 000089FF: 	SLEEP	15
    SLEEP(15, 1);
    // asm 00008A01: 	CALL	SCREENWIPE_OPEN
    SCREENWIPE_OPEN();
    // asm 00008A02: 	LDL	whitehse_grp,AR2
    // asm 00008A03: 	CALL	LOAD_SINGLE_SECTION
    LOAD_SINGLE_SECTION((LOAD_SINGLE_SECTION_GROUP*)ROM_PTR(whitehse_grp_ROM));
    // asm 00008A04: 	CALL	START_ANIMATIONS
    START_ANIMATIONS();
    // asm 00008A05: 	CREATE	HOTTUB_WATERVOL,1235h
    CREATE(HOTTUB_WATERVOL, 0x1235, &(PROC_CONTEXT){ 0 });
    // asm 00008A08: 	LDI	@_MODE,R0
    // asm 00008A09: 	OR	MINFIN|MWATER,R0
    // asm 00008A0A: 	STI	R0,@_MODE
    _MODE |= MINFIN | MWATER;
    // asm 00008A0B: 	SLEEP	5
    SLEEP(5, 2);
    // asm 00008A0D: 	CREATE	PREZSPEAK,1234h
    CREATE(PREZSPEAK, 0x1234, &(PROC_CONTEXT){ 0 });
    // asm 00008A10: 	SLEEP	25
    SLEEP(25, 3);
    // asm 00008A12: 	LDI	@PRES,AR2
    // asm 00008A13: 	CALL	OBJ_DELETE
    OBJ_DELETE(PRES);
    // asm 00008A14: 	SLEEP	30
    SLEEP(30, 4);
    // asm 00008A16: 	LDI	1,R0
    // asm 00008A17: 	STI	R0,@NOAERASE
    NOAERASE = 1;
    // asm 00008A18: 	LDI	180,AR5
    p->ctx.HOTTUB_SCENE.loop_count = 180;
    // ;	LDI	210,AR5
HOTTUB_LPB:
    // asm 00008A19: HOTTUB_LPB
    // asm 00008A19: 	LDI	@CAMERAPOSI,AR6
    // asm 00008A1A: 	LDF	*+AR6(Z),R0
    // asm 00008A1B: 	FLOAT	-1500,R1
    // asm 00008A1C: 	SUBF	R0,R1,R2
    // ;	MPYF	0.02,R2
    // asm 00008A1D: 	MPYF	0.017,R2
    // asm 00008A1E: 	ADDF	R2,R0
    // asm 00008A1F: 	STF	R0,*+AR6(Z)
    {
        const c3x_reg_t z = C3X_LDF(_CAMERAPOS.Z);
        _CAMERAPOS.Z = C3X_STF(C3X_ADD(z, C3X_MUL_IMM(C3X_SUB(C3X_FROM_INT(-1500), z), 0.017)));
    }
    // asm 00008A20: 	LDF	*+AR6(Y),R0
    // asm 00008A21: 	FLOAT	-4300,R1
    // asm 00008A22: 	SUBF	R0,R1,R2
    // asm 00008A23: 	MPYF	0.04,R2
    // asm 00008A24: 	ADDF	R2,R0
    // asm 00008A25: 	STF	R0,*+AR6(Y)
    {
        const c3x_reg_t y = C3X_LDF(_CAMERAPOS.Y);
        _CAMERAPOS.Y = C3X_STF(C3X_ADD(y, C3X_MUL_IMM(C3X_SUB(C3X_FROM_INT(-4300), y), 0.04)));
    }
    // asm 00008A26: 	SLEEP	1
    SLEEP(1, 5);
    // asm 00008A28: 	DBU	AR5,HOTTUB_LPB
    p->ctx.HOTTUB_SCENE.loop_count -= 1;
    if (p->ctx.HOTTUB_SCENE.loop_count >= 0) {
        goto HOTTUB_LPB;
    }
    // asm 00008A29: 	SLEEP	300
    SLEEP(300, 6);
    // asm 00008A2B: 	CALL	SCREENWIPE_CLOSE
    SCREENWIPE_CLOSE();
    // asm 00008A2C: 	LDI	1235h,R0
    // asm 00008A2D: 	LDI	-1,R1
    // asm 00008A2E: 	CALL	PRC_KILLALL
    PRC_KILLALL(0x1235, -1);
    // asm 00008A2F: 	LDI	FIREHYDRSND,AR2
    // asm 00008A30: 	CALL	KILLSNDFX
    KILLSNDFX(FIREHYDRSND);
    // asm 00008A31: 	SOND1	CLIN8
    SOND1(CLIN8);
    // asm 00008A33: 	SLEEP	15
    SLEEP(15, 7);
    // asm 00008A35: 	SONDFX	CROWD1
    SONDFX(CROWD1);
    // asm 00008A37: 	SONDFX	CROWDROAR
    SONDFX(CROWDROAR);
    // asm 00008A39: 	LDI	100,AR5
    p->ctx.HOTTUB_SCENE.loop_count = 100;
HOTTUB_LPB2:
    // asm 00008A3A: HOTTUB_LPB2
    // asm 00008A3A: 	LDI	@CAMERAPOSI,AR6
    // asm 00008A3B: 	LDF	*+AR6(Z),R0
    // asm 00008A3C: 	FLOAT	-12000,R1
    // asm 00008A3D: 	SUBF	R0,R1,R2
    // asm 00008A3E: 	MPYF	0.01,R2
    // asm 00008A3F: 	ADDF	R2,R0
    // asm 00008A40: 	STF	R0,*+AR6(Z)
    {
        const c3x_reg_t z = C3X_LDF(_CAMERAPOS.Z);
        _CAMERAPOS.Z = C3X_STF(C3X_ADD(z, C3X_MUL_IMM(C3X_SUB(C3X_FROM_INT(-12000), z), 0.01)));
    }
    // asm 00008A41: 	CMPI	60,AR5
    // asm 00008A42: 	BNE	HOTTT
    if (p->ctx.HOTTUB_SCENE.loop_count != 60) {
        goto HOTTT;
    }
    // asm 00008A43: 	SOND1	CLIN5
    SOND1(CLIN5);
    // asm 00008A45: 	LDI	3,R0 		;COOL LAST YEEHAH
    // asm 00008A46: 	LDI	130,R1
    // asm 00008A47: 	CALL	SET_TRACK_VOL
    SET_TRACK_VOL(3, 130); // ;COOL LAST YEEHAH
HOTTT:
    // asm 00008A48: 	SLEEP	1
    SLEEP(1, 8);
    // asm 00008A4A: 	DBU	AR5,HOTTUB_LPB2
    p->ctx.HOTTUB_SCENE.loop_count -= 1;
    if (p->ctx.HOTTUB_SCENE.loop_count >= 0) {
        goto HOTTUB_LPB2;
    }
    // ;moved to bonus.asm
    // ;Wed Mar 8 09:52:21 1995
    // ;
    // ;	SLEEP	1
    // ;
    // ;	CALL	OBJ_INIT
    // ;	CALL	INIT_DRONES	;initialize DRONE tracker system
    // ;	CALL	DYNAOBJ_INIT	;initialize DYNAMIC OBJECTS
    // ;	CALL	CARB_INIT	;initialize CAR BLOCKS
    // ;	CALL	INIT_RDDEBRIS	;initialize ROAD DEBRIS list(s)
    // ;
    // ;
    // ;	LDI	1234h,R0
    // ;	LDI	-1,R1
    // ;	CALL	PRC_KILLALL
    // ;
    // ;
    // ;	LDI	SPAWNER_C|ANIMATION_T,R0
    // ;	LDI	-1,R1
    // ;	CALL	PRC_KILLALL
    // ;
    // ;
    // ;	LDL	dc_shared_PALETTES,AR2
    // ;	CALL	dealloc_section
    // ;	LDL	finale_PALETTES,AR2
    // ;	CALL	dealloc_section
    // asm 00008A4B: 	RETP
    return;
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
static void HOTTUB_WATERVOL(PROC* p) {
    OBJ* obj;
    c3x_reg_t distance;
    c3x_reg_t dz;
    int volume;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

HOTTUB_WATERVOL_LP:
    // asm 00008A4F: 	LDI	@WATCHOBJ,AR4
    obj = WATCHOBJ;
    // asm 00008A50: 	LDF	*+AR4(OPOSX),R0
    // asm 00008A51: 	LDI	@CAMERAPOSI,AR0
    // asm 00008A52: 	SUBF	*+AR0(X),R0
    distance = C3X_SUB(C3X_LDF(obj->pos.X), C3X_LDF(_CAMERAPOS.X));
    // asm 00008A53: 	MPYF	R0,R0
    distance = C3X_MUL(distance, distance);
    // asm 00008A54: 	LDF	*+AR4(OPOSZ),R2
    // asm 00008A55: 	SUBF	*+AR0(Z),R2
    dz = C3X_SUB(C3X_LDF(obj->pos.Z), C3X_LDF(_CAMERAPOS.Z));
    // asm 00008A56: 	MPYF	R2,R2
    dz = C3X_MUL(dz, dz);
    // asm 00008A57: 	ADDF	R0,R2
    // asm 00008A58: 	CALL	SQRT
    distance = SQRT(C3X_ADD(dz, distance));
    // 	;from  0-12,000  255
    // 	;12,001-64,000  255-110
    // 	;
    // asm 00008A59: 	FLOAT	2000,R1
    // asm 00008A5A: 	CMPF	R1,R0
    // asm 00008A5B: 	BGT	NDOO
    if (C3X_GT(distance, C3X_FROM_INT(2000))) {
        goto NDOO;
    }
    // asm 00008A5C: 	LDI	205,R2
    volume = 205;
    // asm 00008A5D: 	BU	BIBO
    goto BIBO;
NBIBO:
    // asm 00008A5E: LDI	10,R2
    volume = 10;
    // asm 00008A5F: 	BU	BIBO
    goto BIBO;
NDOO:
    // asm 00008A60: 	FLOAT	12000,R2
    // asm 00008A61: 	CMPF	R2,R0
    // asm 00008A62: 	BGT	NBIBO
    if (C3X_GT(distance, C3X_FROM_INT(12000))) {
        goto NBIBO;
    }
    // asm 00008A63: 	SUBF	R1,R0
    distance = C3X_SUB(distance, C3X_FROM_INT(2000));
    // asm 00008A64: 	MPYFL	0.0001,R0		;1/50,000
    distance = C3X_MUL(distance, C3X_LDF(WATERVOL_SCALE)); // ;1/50,000
    // asm 00008A65: 	SUBRF	1.0,R0
    distance = C3X_RSUB_IMM(1.0, distance);
    // asm 00008A66: 	MPYF	205,R0
    distance = C3X_MUL_IMM(distance, 205);
    // asm 00008A67: 	FIX	R0,R2
    volume = C3X_FIX(distance);
    // asm 00008A68: 	CMPI	180,R2
    // asm 00008A69: 	LDIGT	180,R2
    if (volume > 180) {
        volume = 180;
    }
BIBO:
    // asm 00008A6A: LDI	FIREHYDRSND,AR2
    // asm 00008A6B: 	CALL	AMBIENCE_SOUND
    AMBIENCE_SOUND(FIREHYDRSND, volume);
    // asm 00008A6C: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00008A6E: 	BU	HOTTUB_WATERVOL
    goto HOTTUB_WATERVOL_LP;
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
static void PREZSPEAK(PROC* p) {
    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    case 4:
        goto PROC_RESUME_4;
    case 5:
        goto PROC_RESUME_5;
    case 6:
        goto PROC_RESUME_6;
    case 7:
        goto PROC_RESUME_7;
    case 8:
        goto PROC_RESUME_8;
    case 9:
        goto PROC_RESUME_9;
    case 10:
        goto PROC_RESUME_10;
    }

    // asm 00008A6F: 	SLEEP	25
    SLEEP(25, 1);
    // asm 00008A71: 	SONDFX	CROWDROAR
    SONDFX(CROWDROAR);
    // asm 00008A73: 	SLEEP	25
    SLEEP(25, 2);
    // asm 00008A75: 	SOND1	CLIN1	;Croozin USA
    SOND1(CLIN1); // ;Croozin USA
    // asm 00008A77: 	SLEEP	44
    SLEEP(44, 3);
    // asm 00008A79: 	SOND1	CLIN2	;Come on Down
    SOND1(CLIN2); // ;Come on Down
    // asm 00008A7B: 	SONDFX	CROWD1
    SONDFX(CROWD1);
    // asm 00008A7D: 	SLEEP	75
    SLEEP(75, 4);
    // asm 00008A7F: 	SOND1	CLIN3	;I luv this job
    SOND1(CLIN3); // ;I luv this job
    // asm 00008A81: 	SONDFX	CROWDROAR
    SONDFX(CROWDROAR);
    // asm 00008A83: 	SLEEP	50
    SLEEP(50, 5);
    // asm 00008A85: 	SOND1	CLIN5	;Yee HAW
    SOND1(CLIN5); // ;Yee HAW
    // asm 00008A87: 	SLEEP	40
    SLEEP(40, 6);
    // asm 00008A89: 	SOND1	CLIN4	;Come in the hot tub
    SOND1(CLIN4); // ;Come in the hot tub
    // asm 00008A8B: 	SLEEP	60
    SLEEP(60, 7);
    // asm 00008A8D: 	SOND1	CHICKCHEER
    SOND1(CHICKCHEER);
    // asm 00008A8F: 	SLEEP	70
    SLEEP(70, 8);
    // asm 00008A91: 	SOND1	CLIN6	;Well Hoo Eee
    SOND1(CLIN6); // ;Well Hoo Eee
    // asm 00008A93: 	SLEEP	30
    SLEEP(30, 9);
    // asm 00008A95: 	SONDFX	MOO
    SONDFX(MOO);
    // asm 00008A97: 	SLEEP	40
    SLEEP(40, 10);
    // asm 00008A99: 	SOND1	CLIN7	;Hey Doggie
    SOND1(CLIN7); // ;Hey Doggie
    // asm 00008A9B: 	DIE
    DIE();
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
static void START_ANIMATIONS(void) {
    OBJ** link;
    OBJ* obj;
    u32 id;

    // asm 00008A9C: 	LDI	@OACTIVEI,AR4
    link = &OACTIVEI;
ODC:
    // asm 00008A9D: LDI	*AR4,R3
    // asm 00008A9E: 	BZ	ODCX
    if (*link == NULL) {
        goto ODCX;
    }
    // asm 00008A9F: 	LDI	R3,AR4
    obj = *link;
    link = &obj->link;
ODCL2:
    // asm 00008AA0: LDI	*+AR4(OID),R2
    id = obj->id;
    // asm 00008AA1: 	CMPI	6D0h,R2
    // asm 00008AA2: 	BNE	HHTT
    if (id != 0x6D0) {
        goto HHTT;
    }
    // asm 00008AA3: 	CALL	HT_HUNGH
    HT_HUNGH(obj);
    // asm 00008AA4: 	BU	ODC
    goto ODC;
HHTT:
    // asm 00008AA5: 	CMPI	621h,R2
    // asm 00008AA6: 	BNE	NTT1
    if (id != 0x621) {
        goto NTT1;
    }
    // asm 00008AA7: 	CALL	HT_HOTTUB
    HT_HOTTUB(obj);
    // asm 00008AA8: 	BU	ODC
    goto ODC;
NTT1:
    // asm 00008AA9: 	CMPI	622h,R2
    // asm 00008AAA: 	BNE	NTT1A
    if (id != 0x622) {
        goto NTT1A;
    }
    // asm 00008AAB: 	CALL	HT_HILLY
    HT_HILLY(obj);
    // asm 00008AAC: 	BU	ODC
    goto ODC;
NTT1A:
    // asm 00008AAD: 	CMPI	623h,R2
    // asm 00008AAE: 	BNE	NTT1B
    if (id != 0x623) {
        goto NTT1B;
    }
    // asm 00008AAF: 	CALL	HT_GIRL
    HT_GIRL(obj);
    // asm 00008AB0: 	BU	ODC
    goto ODC;
NTT1B:
    // asm 00008AB1: 	CMPI	615h,R2
    // asm 00008AB2: 	BNE	NTT2
    if (id != 0x615) {
        goto NTT2;
    }
    // asm 00008AB3: 	CALL	HT_RADAR
    HT_RADAR(obj);
    // asm 00008AB4: 	BU	ODC
    goto ODC;
NTT2:
    // asm 00008AB5: CMPI	616h,R2
    // asm 00008AB6: 	BNE	ODC
    if (id != 0x616) {
        goto ODC;
    }
    // asm 00008AB7: 	CALL	HT_STAGENT
    HT_STAGENT(obj);
    // asm 00008AB8: 	BU	ODC
    goto ODC;
ODCX:
    // asm 00008AB9: 	RETS

}

// *----------------------------------------------------------------------------

/* asm: ANI_HOTTUB	.word	htub,htub1,htub2,htub3,htub4,htub5,-1 */
/* asm: 	 */
static int ANI_HOTTUB[] = {
    htub_ROM,
    htub1_ROM,
    htub2_ROM,
    htub3_ROM,
    htub4_ROM,
    htub5_ROM,
    -1,
};
/* asm: HILLANI		.word	hilly1,hilly2,hilly3,hilly4,hilly5,hilly6,-1 */
/* asm: 	 */
static int HILLANI[] = {
    hilly1_ROM,
    hilly2_ROM,
    hilly3_ROM,
    hilly4_ROM,
    hilly5_ROM,
    hilly6_ROM,
    -1,
};
/* asm: GIRLANI		.word	girl1,girl2,girl3,girl4,girl5,girl6,-1 */
/* asm: 	 */
static int GIRLANI[] = {
    girl1_ROM,
    girl2_ROM,
    girl3_ROM,
    girl4_ROM,
    girl5_ROM,
    girl6_ROM,
    -1,
};
// ;hott1,hott2,hott3,hott4,hott5,hott6,-1

/* asm: ANI_RADAR	.word	rad1,rad2,rad3,rad4,rad5,rad6,rad7,rad8,rad9,-1 */
/* asm: 	 */
static int ANI_RADAR[] = {
    rad1_ROM,
    rad2_ROM,
    rad3_ROM,
    rad4_ROM,
    rad5_ROM,
    rad6_ROM,
    rad7_ROM,
    rad8_ROM,
    rad9_ROM,
    -1,
};
/* asm: ANI_STAG	.word	stagent1,stagent2,stagent3,5,stagent2,-1 */
/* asm: 	 */
/* asm: 	 */
static int ANI_STAG[] = {
    stagent1_ROM,
    stagent2_ROM,
    stagent3_ROM,
    5,
    stagent2_ROM,
    -1,
};

/* HT_*: an object of the White House scene (AR4) starts its loop of frames (AR6) in a PLAINANI_PROC. */
static void HT_START_ANI(void (*proc_func)(PROC*), OBJ* obj, const int* script) {
    PROC_CONTEXT* ctx = NEW_PROC_CONTEXT();
    ctx->HOTTUB_ANI.obj = obj;
    ctx->HOTTUB_ANI.script = script;
    ctx->HOTTUB_ANI.script_index = 0;
    CREATE(proc_func, SPAWNER_C | ANIMATION_T, ctx);
}

static void HT_HUNGH(OBJ* obj /*AR4*/) {
    // asm 00008AE4: 	PUSH	AR6
    // ;	LDI	*+AR4(OPLINK),AR2
    // ;	CALL	PRC_KILL
    // ;	LDI	*+AR4(OFLAGS),R0
    // ;	ANDN	O_POSTER,R0
    // ;	STI	R0,*+AR4(OFLAGS)
    // asm 00008AE5: 	LDF	1.2,R0
    // asm 00008AE6: 	STF	R0,*+AR4(OMAT00)
    obj->omatrix.mat00 = C3X_STF_IMM(1.2);
    // asm 00008AE7: 	STF	R0,*+AR4(OMAT11)
    obj->omatrix.mat11 = C3X_STF_IMM(1.2);
    // asm 00008AE8: 	STF	R0,*+AR4(OMAT22)
    obj->omatrix.mat22 = C3X_STF_IMM(1.2);
    // asm 00008AE9: 	LDI	@HUNGH_ANISI,AR6
    // asm 00008AEA: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, HUNGH_ANISI);
    // asm 00008AED: 	POP	AR6
    // asm 00008AEE: 	RETS
}

static void HT_RUT(OBJ* obj /*AR4*/) {
    // asm 00008AEF: 	PUSH	AR6
    // asm 00008AF0: 	LDI	*+AR4(OPLINK),AR2
    // asm 00008AF1: 	CALL	PRC_KILL
    PRC_KILL(obj->plink);
    // asm 00008AF2: 	LDI	*+AR4(OFLAGS),R0
    // asm 00008AF3: 	ANDN	O_POSTER,R0
    // asm 00008AF4: 	STI	R0,*+AR4(OFLAGS)
    obj->flags &= ~O_POSTER;
    // asm 00008AF5: 	LDI	@RUT_ANISI,AR6
    // asm 00008AF6: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, RUT_ANISI);
    // asm 00008AF9: 	POP	AR6
    // asm 00008AFA: 	RETS
}

/* asm: WATCHOBJ	.bss	WATCHOBJ,1 */
OBJ* WATCHOBJ;

static void HT_HILLY(OBJ* obj /*AR4*/) {
    // asm 00008AFB: 	PUSH	AR6
    // asm 00008AFC: 	LDI	@HILLANII,AR6
    // asm 00008AFD: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, HILLANII);
    // asm 00008B00: 	POP	AR6
    // asm 00008B01: 	RETS
}

static void HT_GIRL(OBJ* obj /*AR4*/) {
    // asm 00008B02: 	PUSH	AR6
    // asm 00008B03: 	LDI	@GIRLANII,AR6
    // asm 00008B04: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, GIRLANII);
    // asm 00008B07: 	POP	AR6
    // asm 00008B08: 	RETS
}

void HT_HOTTUB(OBJ* obj /*AR4*/) {
    // asm 00008B09: 	PUSH	AR6
    // asm 00008B0A: 	STI	AR4,@WATCHOBJ
    WATCHOBJ = obj;
    // asm 00008B0B: 	LDI	@ANI_HOTTUBI,AR6
    // asm 00008B0C: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, ANI_HOTTUBI);
    // asm 00008B0F: 	POP	AR6
    // asm 00008B10: 	RETS
}

void HT_RADAR(OBJ* obj /*AR4*/) {
    // asm 00008B11: 	PUSH	AR6
    // asm 00008B12: 	LDI	@ANI_RADARI,AR6
    // asm 00008B13: 	CREATE	PLAINANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(PLAINANI_PROC, obj, ANI_RADARI);
    // asm 00008B16: 	POP	AR6
    // asm 00008B17: 	RETS
}

void HT_STAGENT(OBJ* obj /*AR4*/) {
    // asm 00008B18: 	PUSH	AR6
    // asm 00008B19: 	LDI	@ANI_STAGI,AR6
    // asm 00008B1A: 	CREATE	AGENTANI_PROC,SPAWNER_C|ANIMATION_T
    HT_START_ANI(AGENTANI_PROC, obj, ANI_STAGI);
    // asm 00008B1D: 	POP	AR6
    // asm 00008B1E: 	RETS
}

static void PLAINANI_PROC(PROC* p) {
    int frame;

    switch (PROC_RESUME_STATE) {
    case 0:
        // PLAINANI_PROC is also BACKGRND's: validation anchors that one (backgrnd.c).
        break;
    case 1:
        goto PROC_RESUME_1;
    }

PLAINANI_START:
    // asm 00008B1F: 	LDI	AR6,AR5
    p->ctx.HOTTUB_ANI.script_index = 0;
PLAINANI_LP:
    // asm 00008B20: 	LDI	*AR5++,R0
    frame = p->ctx.HOTTUB_ANI.script[p->ctx.HOTTUB_ANI.script_index++];
    // asm 00008B21: 	BLT	PLAINANI_PROC
    if (frame < 0) {
        goto PLAINANI_START;
    }
    // asm 00008B22: 	STI	R0,*+AR4(OROMDATA)
    p->ctx.HOTTUB_ANI.obj->romdata = ROM_PTR((word_addr_t)frame);
    // asm 00008B23: 	LDI	9,R4
    // asm 00008B24: 	RANDN	3
    // asm 00008B26: 	ADDI	R0,R4
    p->ctx.HOTTUB_ANI.ticks = 9 + RANDU0(3);
PPDD:
    // asm 00008B27: SLEEP	1
    SLEEP(1, 1);
    // asm 00008B29: 	SUBI	@NFRAMES,R4
    // asm 00008B2A: 	BLE	PLAINANI_LP
    p->ctx.HOTTUB_ANI.ticks -= NFRAMES;
    if (p->ctx.HOTTUB_ANI.ticks <= 0) {
        goto PLAINANI_LP;
    }
    // asm 00008B2B: 	BU	PPDD
    goto PPDD;
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
static void AGENTANI_PROC(PROC* p) {
    int frame;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    }

AGENTANI_START:
    // asm 00008B2C: 	RANDN	50
    // asm 00008B2E: 	LDI	R0,AR2
    // asm 00008B2F: 	ADDI	20,AR2
    // asm 00008B30: 	CALL	SLEEP
    SLEEP(RANDU0(50) + 20, 1);
    // asm 00008B31: 	LDI	AR6,AR5
    p->ctx.HOTTUB_ANI.script_index = 0;
AGENTANI_LP:
    // asm 00008B32: 	LDI	*AR5++,R0
    frame = p->ctx.HOTTUB_ANI.script[p->ctx.HOTTUB_ANI.script_index++];
    // asm 00008B33: 	BLT	AGENTANI_PROC
    if (frame < 0) {
        goto AGENTANI_START;
    }
    // asm 00008B34: 	CMPI	5,R0
    // asm 00008B35: 	BNE	JKG
    if (frame != 5) {
        goto JKG;
    }
    // asm 00008B36: 	SLEEP	12
    SLEEP(12, 2);
    // asm 00008B38: 	BU	AGENTANI_LP
    goto AGENTANI_LP;
JKG:
    // asm 00008B39: STI	R0,*+AR4(OROMDATA)
    p->ctx.HOTTUB_ANI.obj->romdata = ROM_PTR((word_addr_t)frame);
    // asm 00008B3A: 	LDI	15,R4
    p->ctx.HOTTUB_ANI.ticks = 15;
PPDDA:
    // asm 00008B3B: SLEEP	1
    SLEEP(1, 3);
    // asm 00008B3D: 	SUBI	@NFRAMES,R4
    // asm 00008B3E: 	BLE	AGENTANI_LP
    p->ctx.HOTTUB_ANI.ticks -= NFRAMES;
    if (p->ctx.HOTTUB_ANI.ticks <= 0) {
        goto AGENTANI_LP;
    }
    // asm 00008B3F: 	BU	PPDDA
    goto PPDDA;
}

// *----------------------------------------------------------------------------

/* asm: PC1	SPTR	"CELEBRITY IMPERSONATION" */
static const char PC1[] = "CELEBRITY IMPERSONATION";
/* asm: PC2	SPTR	"POLITICAL CARTOON" */
static const char PC2[] = "POLITICAL CARTOON";

// *----------------------------------------------------------------------------
static void POLITICAL_CARTOON_NOTICE(PROC* p) {
    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

    // asm 00008B42: 	LDI	@PC1,AR2
    // asm 00008B43: 	LDI	15,RC
    // asm 00008B44: 	CALL	POLTXT
    POLTXT(PC1, 15);
    // asm 00008B45: 	SLEEP	26
    SLEEP(26, 1);
    // asm 00008B47: 	LDI	@PC2,AR2
    // asm 00008B48: 	LDI	20,RC
    // asm 00008B49: 	CALL	POLTXT
    POLTXT(PC2, 20);
    // asm 00008B4A: 	DIE
    DIE();
}

static void POLTXT(const char* string /*AR2*/, int ticks /*RC*/) {
    tSHADOW_TEXT text;
    int palette;

    // asm 00008B4B: 	FLOAT	256,R2
    // asm 00008B4C: 	FLOAT	20,R3
    // asm 00008B4D: 	CALL	TEXT_ADDDS
    text = TEXT_ADDDS(string, C3X_FROM_INT(256), C3X_FROM_INT(20), ticks);
    // asm 00008B4E: 	ORM	TXT_CENTER,*+AR0(TEXT_COLOR)
    text.front->color |= TXT_CENTER;
    // asm 00008B51: 	ORM	TXT_CENTER,*+AR1(TEXT_COLOR)
    text.shadow->color |= TXT_CENTER;
    // asm 00008B54: 	LDL	font18_white,AR2
    // asm 00008B55: 	CALL	PAL_FIND_RAW
    palette = PAL_FIND_RAW((tPAL*)ROM_PTR(font18_white_ROM));
    // asm 00008B56: 	STI	R0,*+AR0(TEXT_PAL)
    text.front->palette = (u32)palette;
    // asm 00008B57: 	STI	R0,*+AR1(TEXT_PAL)
    text.shadow->palette = (u32)palette;
    // asm 00008B58: 	RETS
}

// *----------------------------------------------------------------------------

#define BABE_ASTRT PDATA

// *----------------------------------------------------------------------------
void CROWD_IT(void) {
    // asm 00008B59: 	LDI	255,R2
    // asm 00008B5A: 	LDI	CROWD1,AR2
    // asm 00008B5B: 	CALL	AMBIENCE_SOUND
    AMBIENCE_SOUND(CROWD1, 255);
    // asm 00008B5C: 	RETS
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
void BABE_TROPHY(PROC* p) {
    PROC* child_proc;
    PROC_CONTEXT* child_ctx;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        MAME_ASSERT_ORDERING("BABE_TROPHY");
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    case 4:
        goto PROC_RESUME_4;
    case 5:
        goto PROC_RESUME_5;
    case 6:
        goto PROC_RESUME_6;
    case 7:
        goto PROC_RESUME_7;
    }

    // ;	SLEEP	6
    // asm 00008B5D: 	LDI	12,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count = 12;
DABLP3:
    // asm 00008B5E: SLEEP	1
    SLEEP(1, 1);
    // asm 00008B60: 	SUBI	@NFRAMES,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count -= NFRAMES;
    // asm 00008B61: 	CMPI	0,AR5
    // asm 00008B62: 	LDILT	0,AR5
    if (p->ctx.BABE_TROPHY_FRAME.loop_count < 0) {
        p->ctx.BABE_TROPHY_FRAME.loop_count = 0;
    }
    // asm 00008B63: 	DBU	AR5,DABLP3
    p->ctx.BABE_TROPHY_FRAME.loop_count -= 1;
    if (p->ctx.BABE_TROPHY_FRAME.loop_count >= 0) {
        goto DABLP3;
    }
    // asm 00008B64: 	SOND1	GETREADYTUNE
    SOND1(GETREADYTUNE);
    // asm 00008B66: 	CALL	OBJ_GET
    p->ctx.BABE_TROPHY_FRAME.obj = OBJ_GET();
    // asm 00008B67: 	LDI	AR0,AR4
    // asm 00008B68: 	FLOAT	-50,R0
    // asm 00008B69: 	STF	R0,*+AR4(OPOSX)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.X = C3X_STF_INT(-50);
    // asm 00008B6A: 	FLOAT	310,R0
    // asm 00008B6B: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.Y = C3X_STF_INT(310);
    // asm 00008B6C: 	FLOAT	368,R0
    // asm 00008B6D: 	STF	R0,*+AR4(OPOSZ)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.Z = C3X_STF_INT(368);
    // asm 00008B6E: 	LDI	*+AR4(OFLAGS),R0
    // asm 00008B6F: 	OR	O_POSTER|O_NOUROT|O_NOUNIV,R0
    // asm 00008B70: 	STI	R0,*+AR4(OFLAGS)
    p->ctx.BABE_TROPHY_FRAME.obj->flags |= O_POSTER | O_NOUROT | O_NOUNIV;
    // asm 00008B71: 	LDL	here1,R0
    // asm 00008B72: 	STI	R0,*+AR4(OROMDATA)
    p->ctx.BABE_TROPHY_FRAME.obj->romdata = ROM_PTR(here1_ROM);
    // asm 00008B73: 	READAUD	ADJ_GIRLS
    // asm 00008B75: 	CMPI	0,R0
    // asm 00008B76: 	BEQ	NODA
    if (READAUD(ADJ_GIRLS) == 0) {
        goto NODA;
    }
    // asm 00008B77: 	LDI	AR4,AR2
    // asm 00008B78: 	CALL	OBJ_INSERTP
    OBJ_INSERTP(p->ctx.BABE_TROPHY_FRAME.obj);
NODA:
    // asm 00008B79: 	LDL	BABE_TROPHY_SCRIPT,AR6
    p->ctx.BABE_TROPHY_FRAME.script_index = 0;
    // asm 00008B7A: 	STI	AR6,*+AR7(BABE_ASTRT)
    p->ctx.BABE_TROPHY_FRAME.script_start = 0;
    // asm 00008B7B: 	LDI	11,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count = 11;
    // asm 00008B7C: BABE_LP
BABE_LP:
    // asm 00008B7C: 	LDF	*+AR4(OPOSY),R0
    // asm 00008B7D: 	SUBF	3,R0
    // asm 00008B7E: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.Y = C3X_STF(C3X_SUB_IMM(C3X_LDF(p->ctx.BABE_TROPHY_FRAME.obj->pos.Y), 3));
    // asm 00008B7F: 	CALL	BABE_ANI
    BABE_ANI(p);
    // asm 00008B80: 	CALL	CROWD_IT
    CROWD_IT();
    // asm 00008B81: 	SLEEP	1
    SLEEP(1, 2);
    // asm 00008B83: 	LDF	*+AR4(OPOSY),R0
    // asm 00008B84: 	SUBF	3,R0
    // asm 00008B85: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.Y = C3X_STF(C3X_SUB_IMM(C3X_LDF(p->ctx.BABE_TROPHY_FRAME.obj->pos.Y), 3));
    // asm 00008B86: 	CALL	CROWD_IT
    CROWD_IT();
    // asm 00008B87: 	SLEEP	1
    SLEEP(1, 3);
    // asm 00008B89: 	LDF	*+AR4(OPOSY),R0
    // asm 00008B8A: 	SUBF	3,R0
    // asm 00008B8B: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_TROPHY_FRAME.obj->pos.Y = C3X_STF(C3X_SUB_IMM(C3X_LDF(p->ctx.BABE_TROPHY_FRAME.obj->pos.Y), 3));
    // asm 00008B8C: 	CALL	CROWD_IT
    CROWD_IT();
    // asm 00008B8D: 	SLEEP	1
    SLEEP(1, 4);
    // asm 00008B8F: 	DBU	AR5,BABE_LP
    p->ctx.BABE_TROPHY_FRAME.loop_count -= 1;
    if (p->ctx.BABE_TROPHY_FRAME.loop_count >= 0) {
        goto BABE_LP;
    }
    // asm 00008B90: 	LDI	13,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count = 13;
BBD:
    // asm 00008B91: CALL	BABE_ANI
    BABE_ANI(p);
    // asm 00008B92: 	CALL	CROWD_IT
    CROWD_IT();
    // asm 00008B93: 	SLEEP	3
    SLEEP(3, 5);
    // asm 00008B95: 	DBU	AR5,BBD
    p->ctx.BABE_TROPHY_FRAME.loop_count -= 1;
    if (p->ctx.BABE_TROPHY_FRAME.loop_count >= 0) {
        goto BBD;
    }
    // asm 00008B96: 	SONDFX	CHICK_LAUGH
    SONDFX(CHICK_LAUGH);
    // asm 00008B98: 	LDI	27,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count = 27;
    // asm 00008B99: BABE_LP2
BABE_LP2:
    // asm 00008B99: 	CALL	BABE_ANI
    BABE_ANI(p);
    // asm 00008B9A: 	CALL	CROWD_IT
    CROWD_IT();
    // asm 00008B9B: 	SLEEP	3
    SLEEP(3, 6);
    // asm 00008B9D: 	DBU	AR5,BABE_LP2
    p->ctx.BABE_TROPHY_FRAME.loop_count -= 1;
    if (p->ctx.BABE_TROPHY_FRAME.loop_count >= 0) {
        goto BABE_LP2;
    }
    // ;	LDI	25-1,AR5
    // asm 00008B9E: 	LDI	50-1,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count = 50 - 1;
BABLP3:
    // asm 00008B9F: SLEEP	1
    SLEEP(1, 7);
    // asm 00008BA1: 	SUBI	@NFRAMES,AR5
    p->ctx.BABE_TROPHY_FRAME.loop_count -= NFRAMES;
    // asm 00008BA2: 	CMPI	0,AR5
    // asm 00008BA3: 	LDILT	0,AR5
    if (p->ctx.BABE_TROPHY_FRAME.loop_count < 0) {
        p->ctx.BABE_TROPHY_FRAME.loop_count = 0;
    }
    // asm 00008BA4: 	DBU	AR5,BABLP3
    p->ctx.BABE_TROPHY_FRAME.loop_count -= 1;
    if (p->ctx.BABE_TROPHY_FRAME.loop_count >= 0) {
        goto BABLP3;
    }
BABE_TROPHYX:
    // asm 00008BA5: BABE_TROPHYX
    // asm 00008BA5: 	CREATEC	BABE_IBO,UTIL_C
    child_ctx = NEW_PROC_CONTEXT();
    child_ctx->BABE_IBO.obj = p->ctx.BABE_TROPHY_FRAME.obj;
    child_proc = CREATEC(p, BABE_IBO, UTIL_C, child_ctx);
    // asm 00008BA8: 	LDI	*+AR7(BABE_ASTRT),R0
    // asm 00008BA9: 	STI	R0,*+AR0(BABE_ASTRT)
    if (child_proc != NULL) {
        child_proc->ctx.BABE_IBO.script_start = p->ctx.BABE_TROPHY_FRAME.script_start;
    }
    // asm 00008BAA: 	RETP
    return;
    // *
    // *
}

static void BABE_IBO(PROC* p) {
    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    }

    // asm 00008BAE: 	LDI	6,AR5
    p->ctx.BABE_IBO.loop_count = 6;
BABE_LP3:
    // asm 00008BAF: BABE_LP3
    // asm 00008BAF: 	LDF	*+AR4(OPOSY),R0
    // asm 00008BB0: 	ADDF	15,R0
    // asm 00008BB1: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_IBO.obj->pos.Y = C3X_STF(C3X_ADD_IMM(C3X_LDF(p->ctx.BABE_IBO.obj->pos.Y), 15));
    // asm 00008BB2: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00008BB4: 	LDF	*+AR4(OPOSY),R0
    // asm 00008BB5: 	ADDF	15,R0
    // asm 00008BB6: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_IBO.obj->pos.Y = C3X_STF(C3X_ADD_IMM(C3X_LDF(p->ctx.BABE_IBO.obj->pos.Y), 15));
    // asm 00008BB7: 	SLEEP	1
    SLEEP(1, 2);
    // asm 00008BB9: 	LDF	*+AR4(OPOSY),R0
    // asm 00008BBA: 	ADDF	15,R0
    // asm 00008BBB: 	STF	R0,*+AR4(OPOSY)
    p->ctx.BABE_IBO.obj->pos.Y = C3X_STF(C3X_ADD_IMM(C3X_LDF(p->ctx.BABE_IBO.obj->pos.Y), 15));
    // asm 00008BBC: 	SLEEP	1
    SLEEP(1, 3);
    // asm 00008BBE: 	DBU	AR5,BABE_LP3
    p->ctx.BABE_IBO.loop_count -= 1;
    if (p->ctx.BABE_IBO.loop_count >= 0) {
        goto BABE_LP3;
    }
    // asm 00008BBF: 	LDI	0,R0
    // asm 00008BC0: 	LDI	100,R1
    // asm 00008BC1: 	CALL	SET_TRACK_VOL
    SET_TRACK_VOL(0, 100);
    // asm 00008BC2: 	SOND1	MAPTUNE
    SOND1(MAPTUNE);
    // asm 00008BC4: 	DIE
    DIE();
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
/* Steps the trophy girl (AR4) to her script's next frame (AR6), from its start (BABE_ASTRT) again at its end. */
static void BABE_ANI(PROC* p) {
    int romdata;

    // asm 00008BC5: 	LONGROUT
BABE_ANIKK:
    // asm: 	LDI	*AR6++,R0
    romdata = BABE_TROPHY_SCRIPT[p->ctx.BABE_TROPHY_FRAME.script_index];
    p->ctx.BABE_TROPHY_FRAME.script_index += 1;
    // asm: 	BN	BX
    if (romdata < 0) {
        goto BX;
    }
    // asm: 	STI	R0,*+AR4(OROMDATA)
    p->ctx.BABE_TROPHY_FRAME.obj->romdata = ROM_PTR((word_addr_t)romdata);
    // asm: 	RETS
    return;
BX:
    // asm: LDI	*+AR7(BABE_ASTRT),AR6
    p->ctx.BABE_TROPHY_FRAME.script_index = p->ctx.BABE_TROPHY_FRAME.script_start;
    // asm: 	BU	BABE_ANIKK
    goto BABE_ANIKK;
}

// *----------------------------------------------------------------------------

/* asm: BABE_TROPHY_SCRIPT */
/* asm: 	.word	here1 */
/* asm: 	.word	here2 */
/* asm: 	.word	here3 */
/* asm: 	.word	here4 */
/* asm: 	.word	here5 */
/* asm: 	.word	here6 */
/* asm: 	.word	-1 */
/* asm: 	 */
/* asm: 	 */
static int BABE_TROPHY_SCRIPT[] = {
    here1_ROM,
    here2_ROM,
    here3_ROM,
    here4_ROM,
    here5_ROM,
    here6_ROM,
    -1,
};
/* asm: BABE_FLAG_SCRIPT */
/* asm: 	.word	flag1 */
/* asm: 	.word	flag2 */
/* asm: 	.word	flag3 */
/* asm: 	.word	flag4 */
/* asm: 	.word	flag5 */
/* asm: 	.word	flag6 */
/* asm: 	.word	flag7 */
/* asm: 	.word	-1 */
/* asm: 	 */
/* asm: 	 */
/* asm: 	 */
/* asm: 	 */
/* asm: 	 */
static int BABE_FLAG_SCRIPT[] = {
    flag1_ROM,
    flag2_ROM,
    flag3_ROM,
    flag4_ROM,
    flag5_ROM,
    flag6_ROM,
    flag7_ROM,
    -1,
};

/*
 *----------------------------------------------------------------------------
 *
 *
 *
 *
 *
 */
void BABE_WAVEFLAG(PROC* p) {
    int romdata;

    switch (PROC_RESUME_STATE) {
    case 0:
        // MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    case 2:
        goto PROC_RESUME_2;
    case 3:
        goto PROC_RESUME_3;
    case 4:
        goto PROC_RESUME_4;
    case 5:
        goto PROC_RESUME_5;
    }

    // asm 00008BD5: 	READAUD	ADJ_GIRLS
    // asm 00008BD7: 	CMPI	0,R0
    // asm 00008BD8: 	BEQ	SUICIDE
    if (READAUD(ADJ_GIRLS) == 0) {
        DIE();
    }
    // asm 00008BD9: 	CALL	OBJ_GET
    p->ctx.BABE_WAVEFLAG.obj = OBJ_GET();
    // asm 00008BDA: 	LDI	AR0,AR4
    // asm 00008BDB: 	FLOAT	-350,R0
    p->ctx.BABE_WAVEFLAG.obj->pos.X = C3X_STF_INT(-350);
    // asm 00008BDC: 	STF	R0,*+AR4(OPOSX)
    // asm 00008BDD: 	FLOAT	40,R0
    p->ctx.BABE_WAVEFLAG.obj->pos.Y = C3X_STF_INT(40);
    // asm 00008BDE: 	STF	R0,*+AR4(OPOSY)
    // asm 00008BDF: 	FLOAT	368,R0
    p->ctx.BABE_WAVEFLAG.obj->pos.Z = C3X_STF_INT(368);
    // asm 00008BE0: 	STF	R0,*+AR4(OPOSZ)
    // asm 00008BE1: 	LDI	*+AR4(OFLAGS),R0
    // asm 00008BE2: 	OR	O_POSTER|O_NOUROT|O_NOUNIV,R0
    p->ctx.BABE_WAVEFLAG.obj->flags |= O_POSTER | O_NOUROT | O_NOUNIV;
    // asm 00008BE3: 	STI	R0,*+AR4(OFLAGS)
    // asm 00008BE4: 	LDL	flag1,R0
    p->ctx.BABE_WAVEFLAG.obj->romdata = ROM_PTR(flag1_ROM);
    // asm 00008BE5: 	STI	R0,*+AR4(OROMDATA)
    // asm 00008BE6: 	LDI	AR4,AR2
    // asm 00008BE7: 	CALL	OBJ_INSERTP
    OBJ_INSERTP(p->ctx.BABE_WAVEFLAG.obj);
BABEWTLP:
    // asm 00008BE8: 	LDI	@BABE_CONTROL,R0
    // asm 00008BE9: 	BNZ	BABEGO
    if (BABE_CONTROL != 0) {
        goto BABEGO;
    }
    // asm 00008BEA: 	LDF	*+AR4(OPOSX),R0
    // asm 00008BEB: 	FLOAT	-200,R1
    // asm 00008BEC: 	CMPF	R1,R0
    // asm 00008BED: 	BGE	IBO2
    if (C3X_LT(p->ctx.BABE_WAVEFLAG.obj->pos.X, C3X_FROM_INT(-200))) {
        // asm 00008BEE: 	ADDF	5,R0
        p->ctx.BABE_WAVEFLAG.obj->pos.X = C3X_STF(C3X_ADD(p->ctx.BABE_WAVEFLAG.obj->pos.X, C3X_FROM_INT(5)));
        // asm 00008BEF: 	STF	R0,*+AR4(OPOSX)
    }
IBO2:
    // asm 00008BF0: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00008BF2: 	BU	BABEWTLP
    goto BABEWTLP;
BABEGO:
    // asm 00008BF3: 	LDI	17,AR5
    p->ctx.BABE_WAVEFLAG.loop_count = 17;
BABERST:
    // asm 00008BF4: 	LDL	BABE_FLAG_SCRIPT,AR6
    p->ctx.BABE_WAVEFLAG.script_index = 0;
    // asm 00008BF5: BABE_LPWF
BABE_LPWF:
    // asm 00008BF5: 	LDI	*AR6++,R0
    romdata = BABE_FLAG_SCRIPT[p->ctx.BABE_WAVEFLAG.script_index];
    p->ctx.BABE_WAVEFLAG.script_index += 1;
    // asm 00008BF6: 	BN	BABERST
    if (romdata < 0) {
        goto BABERST;
    }
    // asm 00008BF7: 	STI	R0,*+AR4(OROMDATA)
    p->ctx.BABE_WAVEFLAG.obj->romdata = ROM_PTR((word_addr_t)romdata);
    // asm 00008BF8: 	SLEEP	2
    SLEEP(2, 2);
    // asm 00008BFA: 	DBU	AR5,BABE_LPWF
    p->ctx.BABE_WAVEFLAG.loop_count -= 1;
    if (p->ctx.BABE_WAVEFLAG.loop_count >= 0) {
        goto BABE_LPWF;
    }
    // asm 00008BFB: 	SLEEP	5
    SLEEP(5, 3);
    // asm 00008BFD: 	LDI	16,AR5
    p->ctx.BABE_WAVEFLAG.loop_count = 16;
    // asm 00008BFE: BABEOFF
BABEOFF:
    // asm 00008BFE: 	LDF	*+AR4(OPOSX),R0
    // asm 00008BFF: 	SUBF	6,R0
    p->ctx.BABE_WAVEFLAG.obj->pos.X = C3X_STF(C3X_SUB(p->ctx.BABE_WAVEFLAG.obj->pos.X, C3X_FROM_INT(6)));
    // asm 00008C00: 	STF	R0,*+AR4(OPOSX)
    // asm 00008C01: 	SLEEP	1
    SLEEP(1, 4);
    // asm 00008C03: 	LDF	*+AR4(OPOSX),R0
    // asm 00008C04: 	SUBF	6,R0
    p->ctx.BABE_WAVEFLAG.obj->pos.X = C3X_STF(C3X_SUB(p->ctx.BABE_WAVEFLAG.obj->pos.X, C3X_FROM_INT(6)));
    // asm 00008C05: 	STF	R0,*+AR4(OPOSX)
    // asm 00008C06: 	SLEEP	1
    SLEEP(1, 5);
    // asm 00008C08: 	DBU	AR5,BABEOFF
    p->ctx.BABE_WAVEFLAG.loop_count -= 1;
    if (p->ctx.BABE_WAVEFLAG.loop_count >= 0) {
        goto BABEOFF;
    }
    // asm 00008C09: 	LDI	AR4,AR2
    // asm 00008C0A: 	CALL	OBJ_DELETE
    OBJ_PULL(p->ctx.BABE_WAVEFLAG.obj);
    OBJ_FREE(p->ctx.BABE_WAVEFLAG.obj);
    // asm 00008C0B: 	DIE
    DIE();
}
