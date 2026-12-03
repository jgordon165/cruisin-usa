
#include "rroad.h"
#include "../portable/machine.h"
#include "cmos.h"
#include "delta.h"
#include "globals.h"
#include "macs.h"
#include "mproc.h"
#include "obj.h"
#include "pall.h"
#include "sndtab.h"
#include "sys.h"
#include "sysid.h"
#include "text.h"
#include "vunit.h"

/*
 * Source module: asm/RROAD.ASM
 */

void RRSTART_ENGINE(OBJ* obj /*AR4*/);
void RRSTART_BOXCAR(OBJ* obj /*AR4*/);
static void CARFORWARD(PROC* p);
static void CARFORWARD_ENGINE(PROC* p);
void RAMPDOWNTRAINSND(void);
static void RAMPDOWNTRAINSND_PROC(PROC* p);
void FLYTRAIN(OBJ* obj0 /*AR0*/, OBJ* obj1 /*AR1*/, VECTOR* collision_point /*AR3*/);
static void FLYTRAINP(PROC* p);
void DEADCARA(PROC* p);
void GETFLYMAT_TRAIN(OBJ* obj /*AR4*/, PROC* p /*AR7*/);

#define FLYTRAINPI FLYTRAINP

extern MATRIX _MATRIXA;
extern MATRIX _MATRIXB;
extern VECTOR _VECTORA;
extern VECTOR _VECTORB;

/* asm: FREEZE_IT	.bss	FREEZE_IT,1 */
int FREEZE_IT;
/* asm: COLL_POS	.bss	COLL_POS,3 */
static c3x_f32_t COLL_POS[3]; /* X, Y, Z */
/* asm: THE_TRAIN_SPEED	.bss	THE_TRAIN_SPEED,1 */
c3x_f32_t THE_TRAIN_SPEED = C3X_F32_INIT(1.0f);
/* asm: KILL_TRAIN	.bss	KILL_TRAIN,1 */
int KILL_TRAIN;
/* asm: COLL_DIST	.float	117465.0	;distance to collision from engine start */
/* asm: 	 */
static const c3x_f32_t COLL_DIST = C3X_F32_INIT(117465.0f);
#define TRAIN_SPEED 240
#define TRAIN_SPEED_MIN 170
#define TRAIN_SPEED_MAX 280

// *----------------------------------------------------------------------------
void RRSTART_ENGINE(OBJ* obj /*AR4*/) {
    PROC_CONTEXT* ctx;
    PROC* proc;

    // asm 00009B6E: 	LDI	@HEAD2HEAD_ON,R0
    // asm 00009B6F: 	RETSNZ
    if (HEAD2HEAD_ON != 0) {
        return;
    }
    // asm 00009B70: 	LONGROUT
    // asm: 	PUSHFL	R0
    // asm: 	PUSHFL	R1
    // asm: 	PUSHFL	R2
    // asm: 	PUSHFL	R3
    // asm: 	PUSH	AR0
    // asm: 	PUSH	AR2
    // asm: 	CLRI	R0
    // asm: 	STI	R0,@FREEZE_IT
    FREEZE_IT = 0;
    // asm: 	CREATEL	CARFORWARD_ENGINE,DRONE_C|RAILROAD|1
    ctx = NEW_PROC_CONTEXT();
    ctx->RROAD_TRAIN.obj = obj;
    proc = CREATE(CARFORWARD_ENGINE, DRONE_C | RAILROAD | 1, ctx);
    // asm: 	STI	AR0,*+AR4(OPLINK)
    obj->plink = proc;
    // asm: 	LDI	1,R0
    // asm: 	LS	O_PROC_B,R0
    // asm: 	OR	*+AR4(OFLAGS),R0
    // asm: 	STI	R0,*+AR4(OFLAGS)
    obj->flags |= O_PROC;
    // asm: 	LDI	1,R0
    // asm: 	STI	R0,*+AR0(PDATA)
    if (proc != NULL) {
        proc->ctx.RROAD_TRAIN.lead = 1;
    }
    // 	;compute the collision point
    // asm: 	LDF	@COLL_DIST,R2
    // asm: 	LDI	@VECTORBI,AR2
    // asm: 	CLRF	R0
    // asm: 	STF	R0,*+AR2(X)
    VECTORBI.X = C3X_STF_IMM(0);
    // asm: 	STF	R0,*+AR2(Y)
    VECTORBI.Y = C3X_STF_IMM(0);
    // asm: 	STF	R2,*+AR2(Z)
    VECTORBI.Z = C3X_STF(C3X_LDF(COLL_DIST));
    // asm: 	LDF	*+AR4(ORADY),R2
    // asm: 	LDI	@MATRIXBI,AR2
    // asm: 	CALL	FIND_YMATRIX
    FIND_YMATRIX(&MATRIXBI, C3X_LDF(obj->rad.Y));
    // asm: 	LDI	AR2,R2
    // asm: 	LDI	@VECTORBI,AR2
    // asm: 	LDI	AR2,R3
    // asm: 	CALL	MATRIX_MUL
    MATRIX_MUL(&VECTORBI, &MATRIXBI, &VECTORBI);
    // asm: 	LDF	*+AR2(X),R0
    // asm: 	ADDF	*+AR4(OPOSX),R0
    // asm: 	STF	R0,@COLL_POS+X
    COLL_POS[0] = C3X_STF(C3X_ADD(C3X_LDF(VECTORBI.X), C3X_LDF(obj->pos.X)));
    // ;	LDF	*+AR2(Y),R0
    // ;	ADDF	*+AR4(OPOSY),R0
    // ;	STF	R0,@COLL_POS+Y
    // asm: 	LDF	*+AR2(Z),R0
    // asm: 	ADDF	*+AR4(OPOSZ),R0
    // asm: 	STF	R0,@COLL_POS+Z
    COLL_POS[2] = C3X_STF(C3X_ADD(C3X_LDF(VECTORBI.Z), C3X_LDF(obj->pos.Z)));
    // asm: 	FLOAT	TRAIN_SPEED,R0
    // asm: 	STF	R0,@THE_TRAIN_SPEED
    THE_TRAIN_SPEED = C3X_STF_INT(TRAIN_SPEED);
    // asm: 	POP	AR2
    // asm: 	POP	AR0
    // asm: 	POPFL	R3
    // asm: 	POPFL	R2
    // asm: 	POPFL	R1
    // asm: 	POPFL	R0
    // asm: 	RETS
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
void RRSTART_BOXCAR(OBJ* obj /*AR4*/) {
    PROC_CONTEXT* ctx;
    PROC* proc;

    // asm 00009B71: 	LDI	@HEAD2HEAD_ON,R0
    // asm 00009B72: 	RETSNZ
    if (HEAD2HEAD_ON != 0) {
        return;
    }
    // asm 00009B73: 	LONGROUT
    // asm: 	PUSH	R0
    // asm: 	PUSH	R2
    // asm: 	PUSH	AR2
    // asm: 	CREATEL	CARFORWARD,DRONE_C|RAILROAD
    ctx = NEW_PROC_CONTEXT();
    ctx->RROAD_TRAIN.obj = obj;
    proc = CREATE(CARFORWARD, DRONE_C | RAILROAD, ctx);
    // asm: 	STI	AR0,*+AR4(OPLINK)
    obj->plink = proc;
    // asm: 	LDI	1,R0
    // asm: 	LS	O_PROC_B,R0
    // asm: 	OR	*+AR4(OFLAGS),R0
    // asm: 	STI	R0,*+AR4(OFLAGS)
    obj->flags |= O_PROC;
    // asm: 	LDI	0,R0
    // asm: 	STI	R0,*+AR0(PDATA)
    if (proc != NULL) {
        proc->ctx.RROAD_TRAIN.lead = 0;
    }
    // asm: 	POP	AR2
    // asm: 	POP	R2
    // asm: 	POP	R0
    // asm: 	RETS
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
/* A boxcar's process: run right after the engine's, then the engine's code (falls through to CARFORWARD_ENGINE). */
static void CARFORWARD(PROC* p) {
    PROC* engine;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

    // asm 00009B74: 	LDI	DRONE_C|RAILROAD|1,R0
    // asm 00009B75: 	LDI	-1,R1
    // asm 00009B76: 	CALL	PRC_FIND
    engine = PRC_FIND(DRONE_C | RAILROAD | 1, -1);
    // asm 00009B77: 	LDI	AR0,AR2
    // asm 00009B78: 	CALL	PRC_FOLLOW		;FOLLOW THE ENGINE!
    if (engine != NULL) { /* no engine: the board would link this process after address 0 */
        PRC_FOLLOW(engine, p); // ;FOLLOW THE ENGINE!
    }
    PROC_CONTINUE(CARFORWARD_ENGINE, 1);
}

/* RROAD_DIE (in FLYTRAINP), short of its DIE: the car and its drone go. CARFORWARD_ENGINE and DEADCARA branch here. */
static void RROAD_DIE_TAIL(OBJ* obj /*AR4*/, CARBLK* carblk /*AR5*/) {
    FREE_DRONE(obj);
    obj->flags &= ~O_PROC;
    OBJ_DELETE(obj);
    DELCAR(carblk);
}

static void CARFORWARD_ENGINE(PROC* p) {
    OBJ* obj;
    CARBLK* carblk;
    c3x_reg_t dx;
    c3x_reg_t dz;
    c3x_reg_t distance;
    c3x_reg_t previous;
    c3x_reg_t saved_distance;
    c3x_reg_t player_frames;
    c3x_reg_t train_frames;
    c3x_reg_t speed;
    c3x_reg_t value;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

    obj = p->ctx.RROAD_TRAIN.obj;
    // asm 00009B79: 	LDI	*+AR4(OID),IR0
    // asm 00009B7A: 	AND	0Fh,IR0
    // asm 00009B7B: 	STI	IR0,*+AR4(OUSR1)	;SAVE INDEX
    obj->usr1 = obj->id & 0x0F; // ;SAVE INDEX
    // asm 00009B7C: 	LDI	13,R0
    // asm 00009B7D: 	CALL	_CARV0			;RETURNS BLOCK PTR IN AR0
    carblk = _CARV0(obj, 13); // ;RETURNS BLOCK PTR IN AR0
    // asm 00009B7E: 	BC	KKG
    if (carblk != NULL) {
        goto KKG;
    }
    // asm 00009B7F: 	LDI	1,R0
    // asm 00009B80: 	LS	O_PROC_B,R0
    // asm 00009B81: 	LDI	*+AR4(OFLAGS),R1
    // asm 00009B82: 	ANDN	R0,R1
    // asm 00009B83: 	STI	R1,*+AR4(OFLAGS)
    obj->flags &= ~O_PROC;
    // asm 00009B84: 	DIE
    DIE();
KKG:
    // asm 00009B85: LDI	AR0,AR5
    // asm 00009B86: 	LDI	DRONE_C|RAILROAD,R0
    // asm 00009B87: 	STI	R0,*+AR4(OID)
    obj->id = DRONE_C | RAILROAD;
    // asm 00009B88: 	STI	R0,*+AR5(CAR_ID)
    carblk->debug_car_id = DRONE_C | RAILROAD;
    // asm 00009B89: 	STI	R0,*+AR7(PID)
    p->id = DRONE_C | RAILROAD;
    // asm 00009B8A: 	CALL	ADD_DRONE
    ADD_DRONE(obj);
    // asm 00009B8B: 	LDI	*+AR4(OLINK2),R0
    // asm 00009B8C: 	ADDI	0500h,R0
    // asm 00009B8D: 	STI	R0,*+AR7(PDATA+2)
    p->ctx.RROAD_TRAIN.section_link = (u32)obj->link2 + 0x0500;
    // asm 00009B8E: 	CLRI	R0
    // asm 00009B8F: 	STI	R0,*+AR4(OLINK2)	;do not delete
    obj->link2 = 0; // ;do not delete
    // asm 00009B90: 	CLRF	R0
    // asm 00009B91: 	STF	R0,*+AR5(CARBRAKE)
    carblk->brake = C3X_STF_IMM(0);
    // asm 00009B92: 	LDF	*+AR5(CARRDFR),R0
    // asm 00009B93: 	STF	R0,*+AR5(CAROFRDFR)
    carblk->offroad_friction = C3X_STF(C3X_LDF(carblk->road_friction));
    // asm 00009B94: 	LDF	*+AR4(ORADY),R2
    // asm 00009B95: 	CALL	NORMITS
    value = NORMITS(C3X_LDF(obj->rad.Y));
    // asm 00009B96: 	STF	R2,*+AR4(ORADY)
    obj->rad.Y = C3X_STF(value);
    // asm 00009B97: 	STF	R2,*+AR5(CARYROT)
    carblk->y_rotation = C3X_STF(value);
    // asm 00009B98: 	STF	R2,*+AR5(CARVROT)
    carblk->y_velocity_rotation = C3X_STF(value);
    // asm 00009B99: 	LDI	AR4,AR2
    // asm 00009B9A: 	ADDI	OMATRIX,AR2
    // asm 00009B9B: 	CALL	FIND_YMATRIX
    FIND_YMATRIX(&obj->omatrix, value);
    // *Initialize the distance to collision point
    // asm 00009B9C: 	LDF	@COLL_DIST,R2
    // asm 00009B9D: 	MPYF	2,R2
    // asm 00009B9E: 	STF	R2,*+AR7(DELTA_PLYRDIST)
    p->ctx.RROAD_TRAIN.collision_dist = C3X_STF(C3X_MUL_IMM(C3X_LDF(COLL_DIST), 2));
    // *----------------------------------------------------------------------------
    // *
    // *
CARFLP:
    obj = p->ctx.RROAD_TRAIN.obj;
    carblk = obj->carblk;
    // asm 00009B9F: 	LDI	*+AR7(PDATA+2),R0	;CHECK TO SEE IF IT IS IN THE RANGE
    // asm 00009BA0: 	RS	8,R0
    // asm 00009BA1: 	LDI	@SECTIONIDX,R1
    // asm 00009BA2: 	SUBI	@DGROUP_COUNT,R1
    // asm 00009BA3: 	CMPI	R1,R0
    // asm 00009BA4: 	BLT	RROAD_DIE
    if ((int)(p->ctx.RROAD_TRAIN.section_link >> 8) < SECTIONIDX - DGROUP_COUNT) { // ;CHECK TO SEE IF IT IS IN THE RANGE
        goto CARFORWARD_DIE; /* RROAD_DIE, in FLYTRAINP */
    }
    // asm 00009BA5: 	LDI	@FREEZE_IT,R0
    // asm 00009BA6: 	BZ	NLSLP
    if (FREEZE_IT == 0) {
        goto NLSLP;
    }
    // asm 00009BA7: 	LDI	*+AR7(PDATA),R0		;lead engine??
    // asm 00009BA8: 	BZ	NOTLEAD
    if (p->ctx.RROAD_TRAIN.lead == 0) { // ;lead engine??
        goto NOTLEAD;
    }
    // *CHECK IF WAY PAST CROSSING
    // asm 00009BA9: 	LDF	@COLL_POS+X,R0
    // asm 00009BAA: 	SUBF	*+AR4(OPOSX),R0
    dx = C3X_SUB(C3X_LDF(COLL_POS[0]), C3X_LDF(obj->pos.X));
    // asm 00009BAB: 	LDF	@COLL_POS+Z,R2
    // asm 00009BAC: 	SUBF	*+AR4(OPOSZ),R2
    dz = C3X_SUB(C3X_LDF(COLL_POS[2]), C3X_LDF(obj->pos.Z));
    // asm 00009BAD: 	MPYF	R0,R0
    // asm 00009BAE: 	MPYF	R2,R2
    // asm 00009BAF: 	ADDF	R0,R2
    // asm 00009BB0: 	CALL	SQRT		;R0 distance to collision point
    distance = SQRT(C3X_ADD(C3X_MUL(dz, dz), C3X_MUL(dx, dx))); // ;R0 distance to collision point
    // asm 00009BB1: 	LDF 	R0,R2
    // asm 00009BB2: 	LDF	*+AR7(DELTA_PLYRDIST),R1
    previous = C3X_LDF(p->ctx.RROAD_TRAIN.collision_dist);
    // asm 00009BB3: 	STF	R2,*+AR7(DELTA_PLYRDIST)
    p->ctx.RROAD_TRAIN.collision_dist = C3X_STF(distance);
    // asm 00009BB4: 	CMPF	R1,R2
    // asm 00009BB5: 	BLE	REGULAR
    if (C3X_LE(distance, previous)) {
        goto REGULAR;
    }
    // asm 00009BB6: 	FLOAT	15000,R1
    // asm 00009BB7: 	MPYF	6,R1
    // asm 00009BB8: 	CMPF	R1,R2
    // asm 00009BB9: 	BLT	REGULAR
    if (C3X_LT(distance, C3X_MUL_IMM(C3X_FROM_INT(15000), 6))) {
        goto REGULAR;
    }
    // asm 00009BBA: 	LDI	1,R0
    // asm 00009BBB: 	STI	R0,@KILL_TRAIN
    KILL_TRAIN = 1;
    // asm 00009BBC: 	LDI	RR_TRAIN,AR2
    // asm 00009BBD: 	CALL	KILLSNDFX
    KILLSNDFX(RR_TRAIN);
REGULAR:
    // ;
    // ;	find ETA to collision with plyr, and with this vehicle
    // ;
    // asm 00009BBE: 	PUSHF	R2		;save distance to coll point
    saved_distance = C3X_LDF(C3X_STF(distance)); // ;save distance to coll point
    // asm 00009BBF: 	LDI	@PLYCAR,AR0
    // asm 00009BC0: 	LDF	@COLL_POS+X,R0
    // asm 00009BC1: 	SUBF	*+AR0(OPOSX),R0
    dx = C3X_SUB(C3X_LDF(COLL_POS[0]), C3X_LDF(PLYCAR->pos.X));
    // asm 00009BC2: 	LDF	@COLL_POS+Z,R2
    // asm 00009BC3: 	SUBF	*+AR0(OPOSZ),R2
    dz = C3X_SUB(C3X_LDF(COLL_POS[2]), C3X_LDF(PLYCAR->pos.Z));
    // asm 00009BC4: 	MPYF	R0,R0
    // asm 00009BC5: 	MPYF	R2,R2
    // asm 00009BC6: 	ADDF	R0,R2
    // asm 00009BC7: 	CALL	SQRT		;R0 distance to collision point
    distance = SQRT(C3X_ADD(C3X_MUL(dz, dz), C3X_MUL(dx, dx))); // ;R0 distance to collision point
    // asm 00009BC8: 	LDI	@PLYCBLK,AR0
    // asm 00009BC9: 	LDF	*+AR0(CARSPEED),R1
    // asm 00009BCA: 	CALL	DIV_F30		;R0 frames to hit collision point
    player_frames = DIV_F30(distance, C3X_LDF(PLYCBLK->speed)); // ;R0 frames to hit collision point
    // asm 00009BCB: 	LDF	R0,R2
    // asm 00009BCC: 	POPF	R0		;retrieve distance to coll point
    // asm 00009BCD: 	FLOAT	25000,R1
    // asm 00009BCE: 	ADDF	R1,R0
    // asm 00009BCF: 	LDF	@THE_TRAIN_SPEED,R1
    // asm 00009BD0: 	CALL	DIV_F30		;R0
    train_frames = DIV_F30(C3X_ADD(saved_distance, C3X_FROM_INT(25000)), C3X_LDF(THE_TRAIN_SPEED));
    // asm 00009BD1: 	CMPF	R2,R0
    // asm 00009BD2: 	BLT	SLOWDOWN
    if (C3X_LT(train_frames, player_frames)) {
        goto SLOWDOWN;
    }
    // asm 00009BD3: 	BEQ	NOCHANGE
    if (C3X_EQ(train_frames, player_frames)) {
        goto NOCHANGE;
    }
    // asm 00009BD4: 	LDF	0.03,R0
    // asm 00009BD5: 	MPYF	0.1,R0
    // asm 00009BD6: 	CALL	FRAND
    value = FRAND(C3X_MUL_IMM(C3X_IMM_F32(0.03), 0.1));
    // asm 00009BD7: 	SUBRF	1.01,R0
    value = C3X_RSUB_IMM(1.01, value);
    // asm 00009BD8: 	MPYF	@THE_TRAIN_SPEED,R0
    speed = C3X_MUL(value, C3X_LDF(THE_TRAIN_SPEED));
    // asm 00009BD9: 	FLOAT	TRAIN_SPEED_MAX,R1
    // asm 00009BDA: 	CMPF	R1,R0
    // asm 00009BDB: 	LDFGT	R1,R0
    if (C3X_GT(speed, C3X_FROM_INT(TRAIN_SPEED_MAX))) {
        speed = C3X_FROM_INT(TRAIN_SPEED_MAX);
    }
    // asm 00009BDC: 	STF	R0,@THE_TRAIN_SPEED
    THE_TRAIN_SPEED = C3X_STF(speed);
    // asm 00009BDD: 	BU	NOCHANGE
    goto NOCHANGE;
SLOWDOWN:
    // asm 00009BDE: 	LDF	@THE_TRAIN_SPEED,R0
    // asm 00009BDF: 	MPYF	0.99,R0
    speed = C3X_MUL_IMM(C3X_LDF(THE_TRAIN_SPEED), 0.99);
    // asm 00009BE0: 	FLOAT	TRAIN_SPEED_MIN,R1
    // asm 00009BE1: 	CMPF	R1,R0
    // asm 00009BE2: 	LDFLT	R1,R0
    if (C3X_LT(speed, C3X_FROM_INT(TRAIN_SPEED_MIN))) {
        speed = C3X_FROM_INT(TRAIN_SPEED_MIN);
    }
    // asm 00009BE3: 	STF	R0,@THE_TRAIN_SPEED
    THE_TRAIN_SPEED = C3X_STF(speed);
NOCHANGE:
    // asm 00009BE4: 	LDI	RR_TRAIN,AR2
    // asm 00009BE5: 	CALL	MKFXSND
    MKFXSND(RR_TRAIN);
    // asm 00009BE6: 	RANDN	1000
    // asm 00009BE8: 	CMPI	5,R0
    // asm 00009BE9: 	BGT	NOTLEAD
    if (RANDU0(1000) > 5) {
        goto NOTLEAD;
    }
    // asm 00009BEA: 	RANDN	2
    // asm 00009BEC: 	CMPI	0,R0
    // asm 00009BED: 	LDIEQ	RR_HORNL,AR2
    // asm 00009BEE: 	LDINE	RR_HORNS,AR2
    // asm 00009BEF: 	CALL	MKFXSND
    MKFXSND(RANDU0(2) == 0 ? RR_HORNL : RR_HORNS);
NOTLEAD:
    // asm 00009BF0: 	LDI	@KILL_TRAIN,R0
    // asm 00009BF1: 	BNZ	RROAD_DIE
    if (KILL_TRAIN != 0) {
        goto CARFORWARD_DIE; /* RROAD_DIE, in FLYTRAINP */
    }
    // asm 00009BF2:  	LDF	*+AR4(ORADY),R2
    // asm 00009BF3: 	LDI	@MATRIXAI,AR2
    // asm 00009BF4: 	CALL	FIND_YMATRIX
    FIND_YMATRIX(&MATRIXAI, C3X_LDF(obj->rad.Y));
    // asm 00009BF5: 	CALL	CLR_VECTORA
    CLR_VECTORA();
    // asm 00009BF6: 	LDF	@THE_TRAIN_SPEED,R0
    // ;	FLOAT	TRAIN_SPEED,R0
    // asm 00009BF7: 	FLOAT	@NFRAMES,R1
    // asm 00009BF8: 	MPYF	R1,R0
    // asm 00009BF9: 	STF	R0,*+AR2(Z)
    VECTORAI.Z = C3X_STF(C3X_MUL(C3X_LDF(THE_TRAIN_SPEED), C3X_FROM_INT(NFRAMES)));
    // asm 00009BFA: 	LDI	AR2,R3
    // asm 00009BFB: 	LDI	@MATRIXAI,R2
    // asm 00009BFC: 	CALL	MATRIX_MUL
    MATRIX_MUL(&VECTORAI, &MATRIXAI, &VECTORAI);
    // asm 00009BFD: 	LDF	*+AR2(X),R0
    // asm 00009BFE: 	STF	R0,*+AR4(OVELX)
    // asm 00009BFF: 	ADDF	*+AR4(OPOSX),R0
    // asm 00009C00: 	STF	R0,*+AR4(OPOSX)
    obj->vel_x = C3X_STF(C3X_LDF(VECTORAI.X));
    obj->pos.X = C3X_STF(C3X_ADD(C3X_LDF(VECTORAI.X), C3X_LDF(obj->pos.X)));
    // asm 00009C01: 	LDF	*+AR2(Y),R0
    // asm 00009C02: 	STF	R0,*+AR4(OVELY)
    // asm 00009C03: 	ADDF	*+AR4(OPOSY),R0
    // asm 00009C04: 	STF	R0,*+AR4(OPOSY)
    obj->vel_y = C3X_STF(C3X_LDF(VECTORAI.Y));
    obj->pos.Y = C3X_STF(C3X_ADD(C3X_LDF(VECTORAI.Y), C3X_LDF(obj->pos.Y)));
    // asm 00009C05: 	LDF	*+AR2(Z),R0
    // asm 00009C06: 	STF	R0,*+AR4(OVELZ)
    // asm 00009C07: 	ADDF	*+AR4(OPOSZ),R0
    // asm 00009C08: 	STF	R0,*+AR4(OPOSZ)
    obj->vel_z = C3X_STF(C3X_LDF(VECTORAI.Z));
    obj->pos.Z = C3X_STF(C3X_ADD(C3X_LDF(VECTORAI.Z), C3X_LDF(obj->pos.Z)));
    // asm 00009C09: 	CALL	GET_CLOSEST_TRAK
    // asm 00009C0A: 	STI	AR0,*+AR5(CARTRAK)
    carblk->closest_track_piece = OBJ_TO_REF(GET_CLOSEST_TRAK(obj));
    // asm 00009C0B: 	LDF	*+AR4(ORADY),R2
    // asm 00009C0C: 	STF	R2,*+AR5(CARYROT)
    carblk->y_rotation = C3X_STF(C3X_LDF(obj->rad.Y));
    // asm 00009C0D: 	STF	R2,*+AR5(CARVROT)
    carblk->y_velocity_rotation = C3X_STF(C3X_LDF(obj->rad.Y));
    // asm 00009C0E: 	LDF	@THE_TRAIN_SPEED,R0
    // asm 00009C0F: 	STF	R0,*+AR5(CARSPEED)
    carblk->speed = C3X_STF(C3X_LDF(THE_TRAIN_SPEED));
    // asm 00009C10: 	LDF	2,R0
    // asm 00009C11: 	STF	R0,*+AR5(CARMASS)
    carblk->mass = C3X_STF_IMM(2);
NLSLP:
    // asm 00009C12: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00009C14: 	B	CARFLP
    goto CARFLP;
CARFORWARD_DIE:
    RROAD_DIE_TAIL(obj, carblk);
    DIE();
}

// *CHECK IF WAY PAST CROSSING

/*
;
;	find ETA to collision with plyr, and with this vehicle
;
*/

// ;	FLOAT	TRAIN_SPEED,R0

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
void RAMPDOWNTRAINSND(void) {
    // asm 00009C15: 	CREATE	RAMPDOWNTRAINSND_PROC,UTIL_C
    CREATE(RAMPDOWNTRAINSND_PROC, UTIL_C, &(PROC_CONTEXT){ 0 });
    // asm 00009C18: 	RETS
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------
static void RAMPDOWNTRAINSND_PROC(PROC* p) {
    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

    // asm 00009C19: 	LONGROUT
    // asm: 	LDI	255,R5
    p->ctx.RAMPDOWNTRAINSND.volume = 255;
RAMPDOWNTRAINSND_LP:
    // asm: 	SUBI	5,R5
    // asm: 	BLT	RAMPDOWNTRAINSND_DEATH
    p->ctx.RAMPDOWNTRAINSND.volume -= 5;
    if (p->ctx.RAMPDOWNTRAINSND.volume < 0) {
        goto RAMPDOWNTRAINSND_DEATH;
    }
    // asm: 	LDI	R5,R2
    // asm: 	LDI	RR_TRAIN,AR2
    // asm: 	CMPI	@SNDSTR+SND_SIZ+SND_IDX,AR2	;CHECK TRACK1
    // asm: 	BEQ	RDT1
    if (SNDSTR[1].sound_index == (u32)RR_TRAIN) { // ;CHECK TRACK1
        goto RDT1;
    }
    // asm: 	CMPI	@SNDSTR+(2*SND_SIZ)+SND_IDX,AR2	;CHECK TRACK2
    // asm: 	BNE	RDTX				;SOUND NOT ACTIVE, LEAVE...
    if (SNDSTR[2].sound_index != (u32)RR_TRAIN) { // ;CHECK TRACK2
        goto RDTX;                                // ;SOUND NOT ACTIVE, LEAVE...
    }
RDT1:
    // asm: 	CALL	AMBIENCE_SOUND
    AMBIENCE_SOUND(RR_TRAIN, p->ctx.RAMPDOWNTRAINSND.volume);
    // asm: 	SLEEP	1
    SLEEP(1, 1);
    // asm: 	BR	RAMPDOWNTRAINSND_LP
    goto RAMPDOWNTRAINSND_LP;
RAMPDOWNTRAINSND_DEATH:
    // asm: 	LDI	RR_TRAIN,AR2
    // asm: 	CALL	KILLSNDFX
    KILLSNDFX(RR_TRAIN);
RDTX:
    // asm: 	DIE
    DIE();
}

// *----------------------------------------------------------------------------

/*
 *----------------------------------------------------------------------------
 *
 *FLYING TRAIN WRECK
 *
 *	AR0	POINTS TO PLAYER CAR
 *	AR1	POINTS TO CAR TO SEND FLYING
 *	AR4	POINTS TO PLAYER CAR BLOCK
 *	AR5	POINTS TO DRONE CAR BLOCK
 */
void FLYTRAIN(OBJ* obj0 /*AR0*/, OBJ* obj1 /*AR1*/, VECTOR* collision_point /*AR3*/) {
    CARBLK* player_carblk;
    CARBLK* train_carblk;
    PROC_CONTEXT* fly_ctx;
    PROC* fly_proc;
    c3x_reg_t value;

    (void)collision_point;
    // asm 00009C1A: 	LONGROUT
    // asm: 	PUSH	AR0
    // asm: 	PUSH	AR1
    // asm: 	PUSH	AR3
    // asm: 	PUSH	AR4
    // asm: 	PUSH	AR5
    // ;	SONDFX	TRCOL1SND		;TRAIN CRASH SOUND
    // asm: 	SONDFX	TRCOL2SND		;TRAIN CRASH SOUND
    SONDFX(TRCOL2SND); // ;TRAIN CRASH SOUND
    // asm: 	LDI	*+AR0(OCARBLK),AR3
    player_carblk = obj0->carblk;
    // asm: 	LDI	*+AR1(OCARBLK),AR5
    train_carblk = obj1->carblk;
    // asm: 	LDF	*+AR3(CARSPEED),R0
    // asm: 	FLOAT	150,R1
    // asm: 	CMPF	R1,R0
    // asm: 	BGT	IS_FLYING
    if (C3X_GT(C3X_LDF(player_carblk->speed), C3X_FROM_INT(150))) {
        goto IS_FLYING;
    }
    // asm: 	LDI	1,R0
    // asm: 	STI	R0,*+AR5(CAR_BUMP)
    train_carblk->bump_flag = 1;
    // asm: 	BU	FLY1A
    goto FLY1A;
IS_FLYING:
    // asm: 	LDI	@PLYCAR,AR0
    // asm: 	LDI	1,R0
    // asm: 	LSH	O_PROC_B,R0		;PROCESS BIT MASK IN OBJECT STRUCT
    // asm: 	TSTB	*+AR1(OFLAGS),R0	;PROCESS ALREADY ACTIVE	?
    // asm: 	BZ	FLYCAR0A
    if ((obj1->flags & O_PROC) == 0) { // ;PROCESS ALREADY ACTIVE	?
        goto FLYCAR0A;
    }
    // asm: 	LDI	*+AR1(OPLINK),R0	;YES, KILL OFF DRONE PROCESS
    // asm: 	BZ	FLYCAR0A
    if (obj1->plink == NULL) { // ;YES, KILL OFF DRONE PROCESS
        goto FLYCAR0A;
    }
    // asm: 	LDI	R0,AR2
    // asm: 	CALL	PRC_KILL
    PRC_KILL(obj1->plink);
    // asm: 	LDI	0,R0
    // asm: 	STI	R0,*+AR1(OPLINK)
    obj1->plink = NULL;
FLYCAR0A:
    // asm: 	LDI	*+AR0(OCARBLK),AR3	;GET PLAYER'S CAR
    player_carblk = PLYCAR->carblk; // ;GET PLAYER'S CAR
    // asm: 	LDI	*+AR1(OCARBLK),AR5	;GET DRONE TRAIN BLOCK
    train_carblk = obj1->carblk; // ;GET DRONE TRAIN BLOCK
    // asm: 	LDI	AR1,AR4
    // asm: 	LDF	0.20,R0 		;ADD RANDOM ROTATION
    // asm: 	CALL	FRAND
    // asm: 	ADDF	*+AR5(CARVROT),R0
    // asm: 	STF	R0,*+AR5(CARVROT)
    train_carblk->y_velocity_rotation = C3X_STF(C3X_ADD(FRAND(C3X_IMM_F32(0.20)), C3X_LDF(train_carblk->y_velocity_rotation))); // ;ADD RANDOM ROTATION
    // asm: 	LDF	-0.3,R0
    // asm: 	CALL	FRAND
    value = FRAND(C3X_IMM_F32(-0.3));
    // asm: 	ADDF	-0.2,R0
    value = C3X_ADD_IMM(value, -0.2);
    // asm: 	MPYF	1.5,R0			;SPEEDFUDGE FACTOR
    value = C3X_MUL_IMM(value, 1.5); // ;SPEEDFUDGE FACTOR
    // asm: 	MPYF	*+AR3(CARSPEED),R0	;GET CURRENT SPEED
    value = C3X_MUL(value, C3X_LDF(player_carblk->speed)); // ;GET CURRENT SPEED
    // asm: 	CMPF	-65,R0
    // asm: 	LDFLT	-65,R0		  	;MAX VERTICAL VELOCITY
    if (C3X_LT_IMM(value, -65)) {
        value = C3X_IMM_F32(-65); // ;MAX VERTICAL VELOCITY
    }
    // asm: 	STF	R0,*+AR1(OVELY)		;STUFF VERTICAL VELOCITY
    obj1->vel_y = C3X_STF(value); // ;STUFF VERTICAL VELOCITY
    // asm: 	LDI	@FLYTRAINPI,AR2		;GET SIGN FLY PROCESS
    // asm: 	CALL	PRC_CREATE_CHILD	;CREATE A CHILD PROCESS
    /* The ID (R2) is still the caller's: the struck car's class and type, DRONE_C|RAILROAD (COLLA.ASM 2672-2674). */
    fly_ctx = NEW_PROC_CONTEXT();
    fly_ctx->FLYTRAINP.obj = obj1;
    fly_proc = PRC_CREATE_CHILD(CURRENT_PROC, FLYTRAINPI, DRONE_C | RAILROAD, fly_ctx); // ;CREATE A CHILD PROCESS
    // asm: 	STI	AR0,*+AR1(OPLINK)	;SAVE LINK
    obj1->plink = fly_proc; // ;SAVE LINK
    // asm: 	LDI	1,R0
    // asm: 	LSH	O_PROC_B,R0		;PROCESS BIT MASK IN OBJECT STRUCT
    // asm: 	OR	*+AR1(OFLAGS),R0	;SET ATTACHED PROCESS FLAG
    // asm: 	STI	R0,*+AR1(OFLAGS)
    obj1->flags |= O_PROC; // ;SET ATTACHED PROCESS FLAG
    // asm: 	LDI	*+AR1(OLINK3),R0	;ANY MORE CARS???
    // asm: 	BZ 	FLYDONE			;NO
    if (obj1->link3 == 0) { // ;ANY MORE CARS???
        goto FLYDONE;       // ;NO
    }
    // asm: 	LDI	R0,AR1
    obj1 = (OBJ*)obj1->link3;
    // asm: 	LDI	*+AR1(OID),R0
    // asm: 	CMPI	DRONE_C|RAILROAD,R0
    // asm: 	BZ	IS_FLYING
    if (obj1->id == (DRONE_C | RAILROAD)) {
        goto IS_FLYING;
    }
    // *GET PLAYER CAR VELOCITY, SPIN
FLYDONE:
    // asm: 	LDF	*+AR3(CARSPEED),R0  	;CUT SPEED OF PLAYER
    // asm: 	MPYF	0.5,R0
    // asm: 	STF	R0,*+AR3(CARSPEED)
    player_carblk->speed = C3X_STF(C3X_MUL_IMM(C3X_LDF(player_carblk->speed), 0.5)); // ;CUT SPEED OF PLAYER
FLY1A:
    // asm: 	LDF	*+AR3(CARVROT),R0
    // asm: 	ADDF	PI,R0
    // asm: 	STF	R0,*+AR3(CARVROT)
    player_carblk->y_velocity_rotation = C3X_STF(C3X_ADD_IMM(C3X_LDF(player_carblk->y_velocity_rotation), PI));
    // asm: 	LDF	*+AR3(CARSPEED),R0
    // asm: 	CMPF	80,R0
    // asm: 	LDFLT	80,R0
    value = C3X_LDF(player_carblk->speed);
    if (C3X_LT_IMM(value, 80)) {
        value = C3X_IMM_F32(80);
    }
    // asm: 	STF	R0,*+AR3(CARSPEED)
    player_carblk->speed = C3X_STF(value);
    // asm: 	LDI	1,R0
    // asm: 	STI	R0,*+AR3(CAR_SPIN)
    player_carblk->spin_flag = 1;
    // asm: 	LDF	12.0,R0
    // asm: 	STF	R0,*+AR3(CARSPRAD)
    player_carblk->spin_radians = C3X_STF_IMM(12.0);
    // asm: 	LDF	0.1,R0
    // asm: 	STF	R0,*+AR3(CARDROT)
    player_carblk->last_y_rotation = C3X_STF_IMM(0.1);
FLYCARXA:
    // asm: 	POP	AR5
    // asm: 	POP	AR4
    // asm: 	POP	AR3
    // asm: 	POP	AR1
    // asm: 	POP	AR0
    // asm: 	RETS
    return;
}

// *----------------------------------------------------------------------------

// *----------------------------------------------------------------------------

/*
 *
 *FLYING CAR PROCESS
 *AR4=DRONE CAR OBJECT
 *AR5=DRONE CAR BLOCK
 *PDATA=   X RAD
 *PDATA+1= Y RAD
 *PDATA+2= Z RAD
 *PDATA+3= X RAD TOTAL
 *PDATA+4= Y RAD	TOTAL
 *PDATA+5= Z RAD	TOTAL
 *PDATA+6=MATRIX
 *
 */
static void FLYTRAINP(PROC* p) {
    OBJ* obj;
    CARBLK* carblk;
    c3x_reg_t value;
    c3x_reg_t frames;
    c3x_reg_t angle;
    c3x_reg_t speed;
    c3x_reg_t vertical_velocity;
    c3x_reg_t road_delta;
    c3x_reg_t normalized_angle;
    c3x_reg_t absolute_angle;
    c3x_reg_t old_z_rate;
    int done_flag;
    int i;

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
    }

    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // *GET YOUR RADIANS
    // asm 00009C1C: 	LDF	0.2,R0
    // asm 00009C1D: 	CALL	SFRAND
    // asm 00009C1E: 	STF	R0,*+AR7(PDATA)	  	;Z RADIANS
    p->ctx.FLYTRAINP.z_rate = C3X_STF(SFRAND(C3X_IMM_F32(0.2))); // ;Z RADIANS
    // asm 00009C1F: 	LDF	0.05,R0
    // asm 00009C20: 	CALL	SFRAND
    // asm 00009C21: 	STF	R0,*+AR7(PDATA+1)	;Y RADIANS
    p->ctx.FLYTRAINP.y_rate = C3X_STF(SFRAND(C3X_IMM_F32(0.05))); // ;Y RADIANS
    // asm 00009C22: 	LDF	0,R0
    // asm 00009C23: 	STF	R0,*+AR7(PDATA+2)	;X RADIANS (unused)
    p->ctx.FLYTRAINP.x_rate = C3X_STF_IMM(0); // ;X RADIANS (unused)
    // asm 00009C24: 	LDF	0,R0
    // asm 00009C25: 	STF	R0,*+AR7(PDATA+3)	;Z RADIAN TOTAL
    p->ctx.FLYTRAINP.z_total = C3X_STF_IMM(0); // ;Z RADIAN TOTAL
    // asm 00009C26: 	STF	R0,*+AR7(PDATA+5)  	;X RADIAN TOTAL
    p->ctx.FLYTRAINP.x_total = C3X_STF_IMM(0); // ;X RADIAN TOTAL
    // asm 00009C27: 	LDF	*+AR5(CARYROT),R0	;GET CAR Y ROT
    // asm 00009C28: 	STF	R0,*+AR7(PDATA+4)
    p->ctx.FLYTRAINP.y_total = C3X_STF(C3X_LDF(carblk->y_rotation)); // ;GET CAR Y ROT
FLYCARP0A:
    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // asm 00009C29: 	LDI	*+AR4(ODIST),R0		;OUT OF RANGE ??
    // asm 00009C2A: 	CMPI	-6000,R0
    // asm 00009C2B: 	BLT	RROAD_DIE   		;END THIS FARCE
    if (obj->dist < -6000) { // ;OUT OF RANGE ??
        goto RROAD_DIE;      // ;END THIS FARCE
    }
    // asm 00009C2C: 	LDI	*+AR4(OCARBLK),R3	;GET CAR DATA AREA
    // asm 00009C2D: 	CALL	ROADSCAN
    ROADSCAN(obj, obj->carblk); // ;GET CAR DATA AREA
    // asm 00009C2E: 	LDI	*+AR4(OCARBLK),AR5	;GET CAR DATA AREA
    carblk = obj->carblk; // ;GET CAR DATA AREA
    // asm 00009C2F: 	FLOAT	@NFRAMES,R1	 	;ADJUST MATRIX FOR FRAME COUNT
    frames = C3X_FROM_INT(NFRAMES); // ;ADJUST MATRIX FOR FRAME COUNT
    // asm 00009C30: 	LDF	*+AR7(PDATA),R0		;ACCUMULATE X RADIANS
    // asm 00009C31: 	MPYF	R1,R0
    // asm 00009C32: 	ADDF	*+AR7(PDATA+3),R0
    // asm 00009C33: 	STF	R0,*+AR7(PDATA+3)
    p->ctx.FLYTRAINP.z_total = C3X_STF(C3X_ADD(C3X_MUL(C3X_LDF(p->ctx.FLYTRAINP.z_rate), frames), C3X_LDF(p->ctx.FLYTRAINP.z_total))); // ;ACCUMULATE X RADIANS
    // asm 00009C34: 	LDF	*+AR7(PDATA+1),R0      	;ACCUMULATE Y RADIANS
    // asm 00009C35: 	MPYF	R1,R0
    // asm 00009C36: 	ADDF	*+AR7(PDATA+4),R0
    // asm 00009C37: 	STF	R0,*+AR7(PDATA+4)
    p->ctx.FLYTRAINP.y_total = C3X_STF(C3X_ADD(C3X_MUL(C3X_LDF(p->ctx.FLYTRAINP.y_rate), frames), C3X_LDF(p->ctx.FLYTRAINP.y_total))); // ;ACCUMULATE Y RADIANS
    // asm 00009C38: 	CALL	GETFLYMAT_TRAIN		;COMPUTE MATRICES
    GETFLYMAT_TRAIN(obj, p); // ;COMPUTE MATRICES
    // *CONVERT CARVROT,CARSPEED TO OVELX, OVELZ
    // asm 00009C39: 	LDF	*+AR5(CARVROT),R2
    // asm 00009C3A: 	ADDF	1.57,R2		   	;CORRECT FOR 90 DEGREE ERROR
    angle = C3X_ADD_IMM(C3X_LDF(carblk->y_velocity_rotation), 1.57); // ;CORRECT FOR 90 DEGREE ERROR
    // asm 00009C3B: 	CALL	_SINE
    // asm 00009C3C: 	LDF	*+AR5(CARSPEED),R3
    speed = C3X_LDF(carblk->speed);
    // asm 00009C3D: 	MPYF	R3,R0
    // asm 00009C3E: 	STF	R0,*+AR4(OVELZ)	  	;CONVERT TO CARVROT, CARSPEED TO XZVEL
    obj->vel_z = C3X_STF(C3X_MUL(_SINE(angle), speed)); // ;CONVERT TO CARVROT, CARSPEED TO XZVEL
    // asm 00009C3F: 	CALL	_COSI
    // asm 00009C40: 	MPYF	R3,R0
    // asm 00009C41: 	STF	R0,*+AR4(OVELX)
    obj->vel_x = C3X_STF(C3X_MUL(_COSI(angle), speed));
    // asm 00009C42: 	CALL	OVELNADD		;UPDATE VELOCITIES
    OVELNADD(obj); // ;UPDATE VELOCITIES
    // asm 00009C43: 	FLOAT	@NFRAMES,R2
    // asm 00009C44: 	MPYF	2,R2			;FRAME ADJUSTED GRAVITY
    // asm 00009C45: 	ADDF	*+AR4(OVELY),R2
    // asm 00009C46: 	STF	R2,*+AR4(OVELY)
    vertical_velocity = C3X_ADD(C3X_MUL_IMM(C3X_FROM_INT(NFRAMES), 2), C3X_LDF(obj->vel_y)); // ;FRAME ADJUSTED GRAVITY
    obj->vel_y = C3X_STF(vertical_velocity);
    // asm 00009C47: 	FLOAT	300,R1		  	;GOING DOWN TOO MUCH?
    // asm 00009C48: 	CMPF	R1,R2
    // asm 00009C49: 	BGT	RROAD_DIE		;ABORT THE DUDE...
    if (C3X_GT(vertical_velocity, C3X_FROM_INT(300))) { // ;GOING DOWN TOO MUCH?
        goto RROAD_DIE;                                  // ;ABORT THE DUDE...
    }
    // asm 00009C4A: 	CALL	GETTRAK
    GETTRAK(obj, carblk);
    // asm 00009C4B: 	LDF	*+AR4(OVELY),R2		;GET VERTICAL VELOCITY
    // asm 00009C4C: 	BN	FLYCARSLPA		;WERE GOING UP IGNORE IT
    if (C3X_LT(C3X_LDF(obj->vel_y), C3X_FROM_INT(0))) { // ;GET VERTICAL VELOCITY
        goto FLYCARSLPA;                                // ;WERE GOING UP IGNORE IT
    }
    // asm 00009C4D: 	CALL	BOXSCAN		      	;KEEP FALLING!!!
    // asm 00009C4E: 	BNC	FLYCARSLPA
    if (!BOXSCAN(obj, &road_delta)) { // ;KEEP FALLING!!!
        goto FLYCARSLPA;
    }
    // *WERE OVER THE ROAD
FLYCROADA:
    // asm 00009C4F: 	LDF	R0,R0
    // asm 00009C50: 	BGT	FLYCARSLPA		;WERE ABOVE GROUND
    if (C3X_GT(road_delta, C3X_FROM_INT(0))) {
        goto FLYCARSLPA; // ;WERE ABOVE GROUND
    }
    // *WE HIT THE GROUND DUDES
    // asm 00009C51: 	ADDF	*+AR4(OPOSY),R0		;SET HIM ON THE GROUND
    // asm 00009C52: 	STF	R0,*+AR4(OPOSY)
    obj->pos.Y = C3X_STF(C3X_ADD(road_delta, C3X_LDF(obj->pos.Y))); // ;SET HIM ON THE GROUND
    // asm 00009C53: 	LDF	*+AR4(OVELY),R2		;GET VERTICAL VELOCITY
    vertical_velocity = C3X_LDF(obj->vel_y); // ;GET VERTICAL VELOCITY
    // asm 00009C54: 	CMPF	35,R2          		;CHECK FOR MINIMUM
    // asm 00009C55: 	BLT	FLYCARSTOP0A    	;TIME TO STOP
    if (C3X_LT_IMM(vertical_velocity, 35)) { // ;CHECK FOR MINIMUM
        goto FLYCARSTOP0A;                    // ;TIME TO STOP
    }
FLYCROAD1A:
    // asm 00009C56: 	MPYF	-0.5,R2
    // asm 00009C57: 	STF	R2,*+AR4(OVELY)
    obj->vel_y = C3X_STF(C3X_MUL_IMM(vertical_velocity, -0.5));
    // asm 00009C58: 	LDF     *+AR5(CARSPEED),R0	;CUT SPEED IN HALF
    // asm 00009C59: 	MPYF	0.5,R0
    // asm 00009C5A: 	STF	R0,*+AR5(CARSPEED)
    carblk->speed = C3X_STF(C3X_MUL_IMM(C3X_LDF(carblk->speed), 0.5)); // ;CUT SPEED IN HALF
    // asm 00009C5B: 	LDF	*+AR7(PDATA),R0		;CUT DOWN SPIN
    // asm 00009C5C: 	MPYF	0.5,R0
    // asm 00009C5D: 	STF	R0,*+AR7(PDATA)
    p->ctx.FLYTRAINP.z_rate = C3X_STF(C3X_MUL_IMM(C3X_LDF(p->ctx.FLYTRAINP.z_rate), 0.5)); // ;CUT DOWN SPIN
    // asm 00009C5E: 	LDF	*+AR7(PDATA+1),R0
    // asm 00009C5F: 	MPYF	0.5,R0
    // asm 00009C60: 	STF	R0,*+AR7(PDATA+1)
    p->ctx.FLYTRAINP.y_rate = C3X_STF(C3X_MUL_IMM(C3X_LDF(p->ctx.FLYTRAINP.y_rate), 0.5));
    // *MAKE BOUNCE SOUND
    // asm 00009C61: 	LDI	@SCOLLTABI,AR2	   	;RANDOM COLLISION CRUNCH
    // asm 00009C62: 	LDI	3,R0
    // asm 00009C63: 	CALL	DRONESND
    DRONESND(obj, SCOLLTABI, 3); // ;RANDOM COLLISION CRUNCH
FLYCARSLPA:
    // asm 00009C64: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00009C66: 	B	FLYCARP0A
    goto FLYCARP0A;
    // *ROTATE TO QUIESCENT STATE
    // *
FLYCARSTOP0A:
FLYCARSTOPA:
    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // asm 00009C67: 	LDI	*+AR4(ODIST),R0		;OUT OF RANGE ??
    // asm 00009C68: 	CMPI	-6000,R0
    // asm 00009C69: 	BLT	RROAD_DIE   		;END THIS FARCE
    if (obj->dist < -6000) { // ;OUT OF RANGE ??
        goto RROAD_DIE;      // ;END THIS FARCE
    }
    // asm 00009C6A: 	FLOAT	500,R0
    // asm 00009C6B: 	STF	R0,*+AR4(OVELY)		;FORCE ONTO GROUND
    obj->vel_y = C3X_STF_INT(500); // ;FORCE ONTO GROUND
    // asm 00009C6C: 	LDF	*+AR5(CARVROT),R2
    // asm 00009C6D: 	ADDF	1.57,R2		   	;CORRECT FOR 90 DEGREE ERROR
    angle = C3X_ADD_IMM(C3X_LDF(carblk->y_velocity_rotation), 1.57); // ;CORRECT FOR 90 DEGREE ERROR
    // asm 00009C6E: 	CALL	_SINE
    // asm 00009C6F: 	LDF	*+AR5(CARSPEED),R3
    speed = C3X_LDF(carblk->speed);
    // asm 00009C70: 	MPYF	R3,R0
    // asm 00009C71: 	STF	R0,*+AR4(OVELZ)	  	;CONVERT TO CARVROT, CARSPEED TO XZVEL
    obj->vel_z = C3X_STF(C3X_MUL(_SINE(angle), speed)); // ;CONVERT TO CARVROT, CARSPEED TO XZVEL
    // asm 00009C72: 	CALL	_COSI
    // asm 00009C73: 	MPYF	R3,R0
    // asm 00009C74: 	STF	R0,*+AR4(OVELX)
    obj->vel_x = C3X_STF(C3X_MUL(_COSI(angle), speed));
    // asm 00009C75: 	LDF	*+AR5(CARDROT),R0
    // asm 00009C76: 	STF	R0,*+AR7(PDATA+1)	;GET Y SPIN
    p->ctx.FLYTRAINP.y_rate = C3X_STF(C3X_LDF(carblk->last_y_rotation)); // ;GET Y SPIN
    // asm 00009C77: 	LDI	*+AR4(OCARBLK),R3	;GET CAR DATA AREA
    // asm 00009C78: 	CALL	ROADSCAN
    ROADSCAN(obj, obj->carblk); // ;GET CAR DATA AREA
    // asm 00009C79: 	LDI	*+AR4(OCARBLK),AR5	;GET CAR DATA AREA
    carblk = obj->carblk; // ;GET CAR DATA AREA
    // asm 00009C7A: 	LDI	@NFRAMES,RC	 	;ADJUST MATRIX FOR FRAME COUNT
    // asm 00009C7B: 	SUBI	1,RC
    // asm 00009C7C: 	RPTB	FLYCSTLA
    done_flag = 0;
    for (i = 0; i < NFRAMES; i++) { // ;ADJUST MATRIX FOR FRAME COUNT
        // asm 00009C7D: 	LDF	*+AR4(OVELX),R0
        // asm 00009C7E: 	MPYF	0.98,R0			;DECAY VELOCITY
        // asm 00009C7F: 	STF	R0,*+AR4(OVELX)
        // asm 00009C80: 	ADDF	*+AR4(OPOSX),R0
        // asm 00009C81: 	STF	R0,*+AR4(OPOSX)
        value = C3X_MUL_IMM(C3X_LDF(obj->vel_x), 0.98); // ;DECAY VELOCITY
        obj->vel_x = C3X_STF(value);
        obj->pos.X = C3X_STF(C3X_ADD(value, C3X_LDF(obj->pos.X)));
        // asm 00009C82: 	LDF	*+AR4(OVELY),R0
        // asm 00009C83: 	ADDF	*+AR4(OPOSY),R0
        // asm 00009C84: 	STF	R0,*+AR4(OPOSY)
        obj->pos.Y = C3X_STF(C3X_ADD(C3X_LDF(obj->vel_y), C3X_LDF(obj->pos.Y)));
        // asm 00009C85: 	LDF	*+AR4(OVELZ),R0
        // asm 00009C86: 	MPYF	0.98,R0			;DECAY VELOCITY
        // asm 00009C87: 	STF	R0,*+AR4(OVELZ)
        // asm 00009C88: 	ADDF	*+AR4(OPOSZ),R0
        // asm 00009C89: 	STF	R0,*+AR4(OPOSZ)
        value = C3X_MUL_IMM(C3X_LDF(obj->vel_z), 0.98); // ;DECAY VELOCITY
        obj->vel_z = C3X_STF(value);
        obj->pos.Z = C3X_STF(C3X_ADD(value, C3X_LDF(obj->pos.Z)));
        // asm 00009C8A: 	LDF	*+AR7(PDATA),R0		;ACCUMULATE X RADIANS
        // asm 00009C8B: 	MPYF	0.96,R0  		;DAMP IT
        // asm 00009C8C: 	STF	R0,*+AR7(PDATA)		;CUT DOWN ROCK
        // asm 00009C8D: 	ADDF	*+AR7(PDATA+3),R0
        // asm 00009C8E: 	STF	R0,*+AR7(PDATA+3)
        value = C3X_MUL_IMM(C3X_LDF(p->ctx.FLYTRAINP.z_rate), 0.96); // ;DAMP IT
        p->ctx.FLYTRAINP.z_rate = C3X_STF(value);                     // ;CUT DOWN ROCK
        p->ctx.FLYTRAINP.z_total = C3X_STF(C3X_ADD(value, C3X_LDF(p->ctx.FLYTRAINP.z_total)));
        // asm 00009C8F: 	LDF	*+AR7(PDATA+1),R0      	;ACCUMULATE Y RADIANS
        // asm 00009C90: 	MPYF	0.98,R0  		;DAMP IT
        // asm 00009C91: 	STF	R0,*+AR7(PDATA+1)	;CUT DOWN ROCK
        // asm 00009C92: 	STF	R0,*+AR5(CARDROT)	;STORE IN CAR STRUCTURE
        // asm 00009C93: 	ADDF	*+AR7(PDATA+4),R0
        // asm 00009C94: 	STF	R0,*+AR7(PDATA+4)
        value = C3X_MUL_IMM(C3X_LDF(p->ctx.FLYTRAINP.y_rate), 0.98); // ;DAMP IT
        p->ctx.FLYTRAINP.y_rate = C3X_STF(value);                     // ;CUT DOWN ROCK
        carblk->last_y_rotation = C3X_STF(value);                     // ;STORE IN CAR STRUCTURE
        p->ctx.FLYTRAINP.y_total = C3X_STF(C3X_ADD(value, C3X_LDF(p->ctx.FLYTRAINP.y_total)));
        // asm 00009C95: 	LDF	*+AR7(PDATA+3),R2	;CHECK TOTAL X RADIANS
        // asm 00009C96: 	CALL	NORMITS
        normalized_angle = NORMITS(C3X_LDF(p->ctx.FLYTRAINP.z_total)); // ;CHECK TOTAL X RADIANS
        // asm 00009C97: 	ABSF	R2,R3
        absolute_angle = C3X_ABS(normalized_angle);
        // asm 00009C98: 	LDF	*+AR5(CARSPEED),R0	;DECAY SPEED
        // asm 00009C99: 	MPYF	0.98,R0
        // asm 00009C9A: 	STF	R0,*+AR5(CARSPEED)
        speed = C3X_MUL_IMM(C3X_LDF(carblk->speed), 0.98); // ;DECAY SPEED
        carblk->speed = C3X_STF(speed);
        // *CHECK FOR DONE...
        // asm 00009C9B: 	CMPF	10,R0	       		;SPEED DECAYED?
        // asm 00009C9C: 	BGT	FLYCSTP0A	     	;NO, KEEP GOING...
        if (C3X_GT_IMM(speed, 10)) { // ;SPEED DECAYED?
            goto FLYCSTP0A;           // ;NO, KEEP GOING...
        }
        // asm 00009C9D: 	ABSF	*+AR5(CARDROT),R0	;GET ROTATE
        // asm 00009C9E: 	ABSF	*+AR7(PDATA),R1	    	;ADD IN ROCK
        // asm 00009C9F: 	ADDF	R0,R1
        // asm 00009CA0: 	MPYF	10,R1	    		;GET IN RANGE
        value = C3X_ADD(C3X_ABS(C3X_LDF(p->ctx.FLYTRAINP.z_rate)), C3X_ABS(C3X_LDF(carblk->last_y_rotation))); // ;ADD IN ROCK
        value = C3X_MUL_IMM(value, 10);                                                                     // ;GET IN RANGE
        // asm 00009CA1: 	CMPF	0.02,R1			;PETERED OUT?
        // asm 00009CA2: 	BGT	FLYCSTP0A		;NO, KEEP GOING
        if (C3X_GT_IMM(value, 0.02)) { // ;PETERED OUT?
            goto FLYCSTP0A;             // ;NO, KEEP GOING
        }
        // asm 00009CA3: 	CMPF	0.2,R3			;RIGHT SIDE UP?
        // asm 00009CA4: 	BGT	FLYCSTP00A		;NOPE...
        if (C3X_GT_IMM(absolute_angle, 0.2)) { // ;RIGHT SIDE UP?
            goto FLYCSTP00A;                    // ;NOPE...
        }
        // asm 00009CA5: 	LDF	0,R3			;STRAIGHTEN HIM UP!!!
        // asm 00009CA6: 	STF	R3,*+AR7(PDATA+3)
        p->ctx.FLYTRAINP.z_total = C3X_STF_IMM(0); // ;STRAIGHTEN HIM UP!!!
        // asm 00009CA7: 	LDI	2,R0
        // asm 00009CA8: 	B	FLYCCCA			;YES, TIME TO STOP
        done_flag = 2;
        goto FLYCCCA; // ;YES, TIME TO STOP
    FLYCSTP00A:
        // asm 00009CA9: 	CMPF	2.95,R3			;UPSIDE DOWN?
        // asm 00009CAA: 	BLT	FLYCSTP0A		;NOPE
        if (C3X_LT_IMM(absolute_angle, 2.95)) { // ;UPSIDE DOWN?
            goto FLYCSTP0A;                      // ;NOPE
        }
    FLYCSTPA:
        // asm 00009CAB: 	LDI	1,R0	 		;WERE DONE DUDES...
        // asm 00009CAC: 	B	FLYCCCA
        done_flag = 1; // ;WERE DONE DUDES...
        goto FLYCCCA;
        // *ACCELERATE X ROTATION
    FLYCSTP0A:
        // asm 00009CAD: 	LDF	R2,R2
        // asm 00009CAE: 	BN	FLYCSTP1A
        // asm 00009CAF: 	CMPF	1.57,R2
        // asm 00009CB0: 	B 	FLYCSTP2A
    FLYCSTP1A:
        // asm 00009CB1: 	CMPF	-1.57,R2
    FLYCSTP2A:
        // asm 00009CB2: 	LDFLT	-0.01,R0
        // asm 00009CB3: 	LDFGE	0.01,R0
        value = C3X_LT(normalized_angle,
                    C3X_LT(normalized_angle, C3X_FROM_INT(0)) ? C3X_IMM_F32(-1.57) : C3X_IMM_F32(1.57))
            ? C3X_IMM_F32(-0.01)
            : C3X_IMM_F32(0.01);
        // asm 00009CB4: 	MPYF	0.4,R0
        value = C3X_MUL_IMM(value, 0.4);
        // asm 00009CB5: 	ADDF	*+AR7(PDATA),R0
        // asm 00009CB6: 	LDF	*+AR7(PDATA),R1
        old_z_rate = C3X_LDF(p->ctx.FLYTRAINP.z_rate);
        value = C3X_ADD(value, old_z_rate);
        // asm 00009CB7: 	XOR	R0,R1,R2 		;CHECK FOR SIGN CHANGE- MAKE SOUND
        // asm 00009CB8: 	BNN	FLYCSTLA			;NO SOUND
        if (C3X_LT(value, C3X_FROM_INT(0)) == C3X_LT(old_z_rate, C3X_FROM_INT(0))) { // ;CHECK FOR SIGN CHANGE- MAKE SOUND
            goto FLYCSTLA;                                                            // ;NO SOUND
        }
        // asm 00009CB9: 	ABSF	*+AR7(PDATA+3),R2	;CHECK IF AMPLITUDE BIG ENOUGH
        // asm 00009CBA: 	CALL	NORMITS
        // asm 00009CBB: 	ABSF	R2
        absolute_angle = C3X_ABS(NORMITS(C3X_ABS(C3X_LDF(p->ctx.FLYTRAINP.z_total)))); // ;CHECK IF AMPLITUDE BIG ENOUGH
        // asm 00009CBC: 	CMPF	0.08,R2
        // asm 00009CBD: 	BLT	FLYCSTLA			;TOO SMALL OF A ROCK
        if (C3X_LT_IMM(absolute_angle, 0.08)) {
            goto FLYCSTLA; // ;TOO SMALL OF A ROCK
        }
        // asm 00009CBE: 	CMPF	3.06,R2
        // asm 00009CBF: 	BGT	FLYCSTLA			;TOO SMALL OF A UPSIDE DOWN ROCK
        if (C3X_GT_IMM(absolute_angle, 3.06)) {
            goto FLYCSTLA; // ;TOO SMALL OF A UPSIDE DOWN ROCK
        }
        // asm 00009CC0: 	LDI	BOTTOMOUT,AR2		;MAKE BOTTOMOUT SOUND
        // asm 00009CC1: 	PUSHF	R0
        // asm 00009CC2: 	CALL	DRONESND1
        // asm 00009CC3: 	POPF	R0
        DRONESND1(obj, BOTTOMOUT); // ;MAKE BOTTOMOUT SOUND
        value = C3X_LDF(C3X_STF(value));
    FLYCSTLA:
        // asm 00009CC4: STF	R0,*+AR7(PDATA)		;ACCELERATE ROTATION
        p->ctx.FLYTRAINP.z_rate = C3X_STF(value); // ;ACCELERATE ROTATION
        // asm 00009CC5: 	LDI	0,R0			;DONE FLAG
        done_flag = 0; // ;DONE FLAG
    }
FLYCCCA:
    // asm 00009CC6: 	PUSH	R0
    // asm 00009CC7: 	CALL	GETTRAK
    GETTRAK(obj, carblk);
    // ;	CALL	DRONINBZ		;CHECK BOUNDS
    // asm 00009CC8: 	CALL	GETFLYMAT_TRAIN
    GETFLYMAT_TRAIN(obj, p);
    // asm 00009CC9: 	CALL	BOXSCAN		      	;KEEP FALLING!!!
    // asm 00009CCA: 	POP	R1			;CLEAN STACK
    // asm 00009CCB: 	BNC	FLYCARSTPA
    if (!BOXSCAN(obj, &road_delta)) { // ;KEEP FALLING!!!
        goto FLYCARSTPA;
    }
    // asm 00009CCC: 	ADDF	*+AR4(OPOSY),R0		;SET HIM ON THE GROUND
    // asm 00009CCD: 	STF	R0,*+AR4(OPOSY)
    obj->pos.Y = C3X_STF(C3X_ADD(road_delta, C3X_LDF(obj->pos.Y))); // ;SET HIM ON THE GROUND
    // asm 00009CCE: 	LDI	R1,R1			;DONE
    // asm 00009CCF: 	BNE	FLYCARSTPA		;YESSAH
    if (done_flag != 0) { // ;DONE
        goto FLYCARSTPA;  // ;YESSAH
    }
    // asm 00009CD0: 	SLEEP	1
    SLEEP(1, 2);
    // asm 00009CD2: 	B	FLYCARSTOPA
    goto FLYCARSTOPA;
FLYCARSTPA:
    // asm 00009CD3: 	CMPI	2,R1
    // asm 00009CD4: 	BZ	DEADCARA		;RIGHT SIDE UP CARCASS
    if (done_flag == 2) {
        PROC_CONTINUE(DEADCARA, 3); // ;RIGHT SIDE UP CARCASS
        return;
    }
    // *
    // *CAR IS UPSIDE DOWN
    // *
    // asm 00009CD5: 	LDI	*+AR4(OID),R0
    // asm 00009CD6: 	ANDN	TYPE_M,R0
    // asm 00009CD7: 	OR	DEAD_VEH_T,R0
    /* (the dead vehicle's ID computed here is never stored: the next instruction reloads R0) */
    // asm 00009CD8: 	LDF	0,R0			;CLEAR OUT THE SPEED
    // asm 00009CD9: 	STF	R0,*+AR5(CARSPEED)
    carblk->speed = C3X_STF_IMM(0); // ;CLEAR OUT THE SPEED
    // *WAIT FOR OFFSCREEN
FLYCARWTA:
    // asm 00009CDA: 	SLEEP	1
    SLEEP(1, 4);
    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // asm 00009CDC: 	LDI	*+AR4(ODIST),R0	     	;OUT OF RANGE?
    // asm 00009CDD: 	CMPI	-6000,R0
    // asm 00009CDE: 	BLT	RROAD_DIE		;YES CLEAN IT UP...
    if (obj->dist < -6000) { // ;OUT OF RANGE?
        goto RROAD_DIE;      // ;YES CLEAN IT UP...
    }
    // asm 00009CDF: 	LDF	*+AR5(CARSPEED),R0	;ARE WE HIT???
    // asm 00009CE0: 	BZ	FLYCARWTA		;NO, JUST WAIT
    if (C3X_EQ(C3X_LDF(carblk->speed), C3X_FROM_INT(0))) { // ;ARE WE HIT???
        goto FLYCARWTA;                                     // ;NO, JUST WAIT
    }
    // *
    // *UPSIDE DOWN CAR IS HIT
    // *
    // asm 00009CE1: 	LDF	0.1,R0		       	;ROCK HIM A LITTLE
    // asm 00009CE2: 	CALL	SFRAND
    // asm 00009CE3: 	STF	R0,*+AR7(PDATA)	  	;X RADIANS RATE
    p->ctx.FLYTRAINP.z_rate = C3X_STF(SFRAND(C3X_IMM_F32(0.1))); // ;X RADIANS RATE
    // asm 00009CE4: 	B	FLYCARSTOPA		;GO ROCK AND ROLL
    goto FLYCARSTOPA; // ;GO ROCK AND ROLL
    // *CLEAN UP THE MESS...
    // *
RROAD_DIE:
    // asm 00009CE5: 	CALL	FREE_DRONE
    // asm 00009CE6: 	LDI	1,R0
    // asm 00009CE7: 	LS	O_PROC_B,R0
    // asm 00009CE8: 	LDI	*+AR4(OFLAGS),R1
    // asm 00009CE9: 	ANDN	R0,R1
    // asm 00009CEA: 	STI	R1,*+AR4(OFLAGS)
    // asm 00009CEB: 	LDI	AR4,AR2
    // asm 00009CEC: 	CALL	OBJ_DELETE
    // asm 00009CED: 	LDI	AR5,AR2
    // asm 00009CEE: 	CALL	DELCAR
    RROAD_DIE_TAIL(obj, carblk);
    // asm 00009CEF: 	DIE
    DIE();
}

/*
 *----------------------------------------------------------------------------
 *CAR IS RIGHT SIDE UP
 *
 */
void DEADCARA(PROC* p) {
    OBJ* obj;
    CARBLK* carblk;
    u32 id;

    switch (PROC_RESUME_STATE) {
    case 0:
        MAME_ASSERT_FUNCTION_ENTRY();
        break;
    case 1:
        goto PROC_RESUME_1;
    }

    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // asm 00009CF0: 	LDI	*+AR4(OID),R0
    // asm 00009CF1: 	ANDN	TYPE_M,R0
    // asm 00009CF2: 	OR	DEAD_VEH_T,R0
    id = (obj->id & ~(u32)TYPE_M) | DEAD_VEH_T;
    // asm 00009CF3: 	STI	R0,*+AR4(OID)
    obj->id = id;
    // asm 00009CF4: 	STI	R0,*+AR5(CAR_ID)
    carblk->debug_car_id = id;
    // asm 00009CF5: 	STI	R0,*+AR7(PID)
    p->id = id;
    // asm 00009CF6: 	CLRF	R0
    // asm 00009CF7: 	STF	R0,*+AR5(CARTHROTTLE)
    carblk->throttle = C3X_STF_IMM(0);
    // asm 00009CF8: 	STF	R0,*+AR5(CARDROT)
    carblk->last_y_rotation = C3X_STF_IMM(0);
    // asm 00009CF9: 	STF	R0,*+AR5(CARSPEED)
    carblk->speed = C3X_STF_IMM(0);
    // asm 00009CFA: 	LDF	1,R0
    // asm 00009CFB: 	STF	R0,*+AR5(CARBRAKE)
    carblk->brake = C3X_STF_IMM(1);
    // asm 00009CFC: 	LDF	*+AR7(PDATA+4),R0 	;GET Y ROTATION ORIENTATION
    // asm 00009CFD: 	STF	R0,*+AR5(CARVROT)
    carblk->y_velocity_rotation = C3X_STF(C3X_LDF(p->ctx.FLYTRAINP.y_total)); // ;GET Y ROTATION ORIENTATION
    // asm 00009CFE: 	STF	R0,*+AR5(CARYROT)
    carblk->y_rotation = C3X_STF(C3X_LDF(p->ctx.FLYTRAINP.y_total));
    // asm 00009CFF: 	LDI	0,R0
    // asm 00009D00: 	STI	R0,*+AR5(CAR_SPIN)	;CLEAR SPIN
    carblk->spin_flag = 0; // ;CLEAR SPIN
DEADLPA:
    obj = p->ctx.FLYTRAINP.obj;
    carblk = obj->carblk;
    // asm 00009D01: 	LDI	*+AR4(ODIST),R0	      	;DIE OFF WHEN OFFSCREEN
    // asm 00009D02: 	CMPI	-6000,R0
    // asm 00009D03: 	BLT	RROAD_DIE
    if (obj->dist < -6000) { // ;DIE OFF WHEN OFFSCREEN
        RROAD_DIE_TAIL(obj, carblk);
        DIE();
    }
    // asm 00009D04: 	LDF	0,R2			;NO STEERING
    // asm 00009D05: 	CALL	DRONEGO
    DRONEGO(obj, carblk, C3X_IMM_F32(0)); // ;NO STEERING
    // asm 00009D06: 	CALL	GETTRAK
    GETTRAK(obj, carblk);
DEADSLPA:
    // asm 00009D07: 	SLEEP	1
    SLEEP(1, 1);
    // asm 00009D09: 	B	DEADLPA
    goto DEADLPA;
}

// *----------------------------------------------------------------------------

/*
 *----------------------------------------------------------------------------
 *GET MATRIX FOR FLYING CAR
 *
 *
 *PARAMETERS
 *	PDATA+3,4,5 = Z,Y,XRAD		;PDATA+3,4,5 = X,Y,ZRAD
 *	AR4	OBJECT
 *	AR7	PROCESS
 *
 *TRASHES
 *	R2,R3,AR2
 *
 */
void GETFLYMAT_TRAIN(OBJ* obj /*AR4*/, PROC* p /*AR7*/) {
    // asm 00009D0A: 	LONGROUT
    // asm: 	LDI	AR4,AR2
    // asm: 	ADDI	OMATRIX,AR2
    // asm: 	LDF	*+AR7(PDATA+3),R2
    // asm: 	CALL    FIND_ZMATRIX
    FIND_ZMATRIX(&obj->omatrix, C3X_LDF(p->ctx.FLYTRAINP.z_total));
    // asm: 	LDI	@MATRIXAI,AR2
    // asm: 	LDF	*+AR7(PDATA+4),R2
    // asm: 	CALL    FIND_YMATRIX
    FIND_YMATRIX(&MATRIXAI, C3X_LDF(p->ctx.FLYTRAINP.y_total));
    // asm: 	LDI	AR4,R2
    // asm: 	ADDI	OMATRIX,R2
    // asm: 	LDI	R2,R3
    // asm: 	BR	CONCATMAT		;FORMULATE COMBINED MATRIX
    CONCATMAT(&MATRIXAI, (MATRIX*)&obj->omatrix, (MATRIX*)&obj->omatrix); // ;FORMULATE COMBINED MATRIX
}
