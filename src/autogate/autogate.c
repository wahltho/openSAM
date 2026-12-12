/*
 * Modified in the wahltho/openSAM fork on 2026-12-11:
 * Adapt AutoGate ownership, caches, lifecycle and host integration.
 * Change notice added on 2026-12-12.
 */

/*
 * AutoGate
 *
 * (c) Jonathan Harris 2006-2013
 *
 * Licensed under GNU LGPL v2.1.
 *
 * Derived from hotbso/AutoGate 2ad63d432fa07012cfbb810bfab0fb30cf237433.
 * openSAM integration (2026): deferred ownership checks, bounded pose caches,
 * lifecycle invalidation, object-scoped ICAO, no aircraft repositioning.
 * See docs/autogate/ARCHITECTURE.md and third-party/autogate/NOTICE.md.
 */

#include "autogate.h"
#include "compat.h"

static state_t state = DISABLED;
static float timestamp;
static int plane_type;
static float door_x, door_y, door_z;		/* door offset relative to ref point */

/* Datarefs */
static XPLMDataRef ref_plane_x, ref_plane_y, ref_plane_z, ref_plane_psi;
static XPLMDataRef ref_beacon;
static XPLMDataRef ref_draw_object_x, ref_draw_object_y, ref_draw_object_z, ref_draw_object_psi;
static XPLMDataRef ref_acf_descrip, ref_acf_icao;
static XPLMDataRef ref_acf_cg_y, ref_acf_cg_z;
static XPLMDataRef ref_acf_door_x, ref_acf_door_y, ref_acf_door_z;
static XPLMDataRef ref_total_running_time_sec;

/* Published DataRefs */
static XPLMDataRef ref_vert, ref_lat, ref_moving;
static XPLMDataRef ref_status, ref_icao, ref_id1, ref_id2, ref_id3, ref_id4, ref_lr, ref_track;
static XPLMDataRef ref_azimuth, ref_distance, ref_distance2;

/* Published DataRef values */
static float lat, vert, moving;
static int status, id1, id2, id3, id4, lr, track;
static int icao[4];
static float azimuth, distance, distance2;

/* Internal state */
static float last_gate_x, last_gate_y, last_gate_z;	/* last gate object examined */
static int last_gate_valid, last_dgs_valid, gate_valid, dgs_valid;
static float last_gate_h, last_dgs_h, dgs_h;
static float last_gate_update = 0;		/* and the time we examined it */
static float gate_x, gate_y, gate_z, gate_h;		/* active gate */
static float gate_update=0;			/* and the time we examined it */
static int gate_autogate;				/* active gate is an AutoGate, not a standalone dummy */

static float last_dgs_x, last_dgs_y, last_dgs_z;	/* last dgs object examined */
static float last_dgs_update = 0;		/* and the time we examined it */
static float dgs_x, dgs_y, dgs_z;		/* active DGS */
static float running_state, beacon_last_pos, beacon_off_ts, beacon_on_ts;  /* running state, last switch_pos, ts of last switch action */

/* In this file */
static void newplane(void);
static void resetidle(void);

static XPLMDataRef floatref(char*, XPLMGetDataf_f, float*);
static XPLMDataRef intref(char*, XPLMGetDatai_f, int*);
static XPLMDataRef intarrayref(char *, XPLMGetDatavi_f, int*);
static float getgatefloat(XPLMDataRef);
static int getdgs(void);
static float getdgsfloat(XPLMDataRef);
static int getdgsint(XPLMDataRef);
static int getdgsicao(XPLMDataRef, int*, int, int);

static int localpos(float, float, float, float, float *, float *, float *);
static void updaterefs(float, float, float, float);

static int guard_context(void);
static void stopalert(void) {}
static void playalert(void) {}

/* Known plane descriptions */
static const db_t planedb[]={/* lng   lat  vert  type */
    {"A300",	21.0, -8.0, -1.0,  0},
    {"A310",	18.0, -8.0, -1.0,  1},
    {"A318",	16.7, -6.0, -1.5,  2},
    {"A319",	21.7, -6.0, -1.5,  2},	/* xpfw */
    {"A320-200",16.7, -6.0, -1.5,  2},	/* xpfw */
    {"A320",	18.3, -6.0, -1.4,  2},
    {"A321-200", 2.5, -6.0, -1.5,  2},	/* xpfw */
    {"A321",	17.5, -6.0, -1.4,  2},
    {"A330",	   0,    0,    0,  3},
    {"A340",	19.6, -8.0, -1.2,  4},
    {"A350",	   0,    0,    0,  5},
    {"A380",	23.0, -9.7, -6.0,  6}, /* first door */
    //	{"A380",	56.5, -11,  -6.0,  6}, /* second door */
    {"717",	   0,    0,    0,  7},
    {"737-700",	15.0, -6.0, -1.2,  8},
    {"737 800",	16.8, -5.2, -1.5,  8},	/* xpfw b26*/
    {"737-800",	17.4, -6.0, -1.4,  8},
    {"738", 	17.4, -6.0, -1.4,  8},
    {"737", 	17.4, -6.0, -1.4,  8},
    {"747 400", 30.9, -9.6, -2.2,  9},	/* xpfw */
    {"747", 	31.8, -9.4, -3.8,  9},	/* XP840b6 first door */
    {"757",	   0,    0,    0, 10},
    {"767", 	18.2, -7.5, -1.5, 11},
    {"777 200",	39.8, -9.0, -1.4, 12},	/* xpfw 777-200 ER & LR - note nose is at 18.39 */
    {"777", 	21.7, -9.0, -2.4, 12},
    {"787",	   0,    0,    0, 13},
    {"RJ70",	 6.6, -5.3, -3.0, 14},
    {"RJ 70",	 6.6, -5.3, -3.0, 14},
    {"RJ85",	 5.3, -5.7, -2.0, 14},
    {"RJ 85",	 5.3, -5.7, -2.0, 14},
    {"RJ100",	 0.9, -5.7, -2.0, 14},
    {"RJ 100",	 0.9, -5.7, -2.0, 14},
    {"md-11",	15.9, -7.6, -1.6, 15},
    {"MD11",	17.0, -7.7, -1.4, 15},
};

/* Known plane ICAOs */
static const icao_t icaodb[]={
    {"A30",  0},
    {"A3ST", 0},
    {"A318", 2},
    {"A319", 2},
    {"A32",  2},
    {"A310", 1},	/* Note after A318/A319 */
    {"A33",  3},
    {"A34",  4},
    {"A35",  5},
    {"A38",  6},
    {"B71",  7},
    {"MD8",  7},
    {"MD9",  7},
    {"B73",  8},
    {"E737", 8},
    {"B74",  9},
    {"BSCA", 9},
    {"B75",  10},
    {"B76",  11},
    {"E767", 11},
    {"B77",  12},
    {"B78",  13},
    {"RJ",   14},
    {"B46",  14},
};

/* Canonical ICAOs for known planes */
static char canonical[16][5] = {
    "A300",
    "A310",
    "A320",
    "A330",
    "A340",
    "A350",
    "A380",
    "B717",
    "B737",
    "B747",
    "B757",
    "B767",
    "B777",
    "B787",
    "AVRO",
    "APRH",
};


static int initialize(void)
{
    /* Datarefs */
    ref_plane_x        =XPLMFindDataRef("sim/flightmodel/position/local_x");
    ref_plane_y        =XPLMFindDataRef("sim/flightmodel/position/local_y");
    ref_plane_z        =XPLMFindDataRef("sim/flightmodel/position/local_z");
    ref_plane_psi      =XPLMFindDataRef("sim/flightmodel/position/psi");
    ref_beacon         =XPLMFindDataRef("sim/cockpit2/switches/beacon_on");
    ref_draw_object_x  =XPLMFindDataRef("sim/graphics/animation/draw_object_x");
    ref_draw_object_y  =XPLMFindDataRef("sim/graphics/animation/draw_object_y");
    ref_draw_object_z  =XPLMFindDataRef("sim/graphics/animation/draw_object_z");
    ref_draw_object_psi=XPLMFindDataRef("sim/graphics/animation/draw_object_psi");
    ref_acf_descrip    =XPLMFindDataRef("sim/aircraft/view/acf_descrip");
    ref_acf_icao       =XPLMFindDataRef("sim/aircraft/view/acf_ICAO");
    ref_acf_cg_y       =XPLMFindDataRef("sim/aircraft/weight/acf_cgY_original");
    ref_acf_cg_z       =XPLMFindDataRef("sim/aircraft/weight/acf_cgZ_original");
    ref_acf_door_x     =XPLMFindDataRef("sim/aircraft/view/acf_door_x");
    ref_acf_door_y     =XPLMFindDataRef("sim/aircraft/view/acf_door_y");
    ref_acf_door_z     =XPLMFindDataRef("sim/aircraft/view/acf_door_z");
    ref_total_running_time_sec=XPLMFindDataRef("sim/time/total_running_time_sec");
    if (!ref_plane_x || !ref_plane_y || !ref_plane_z || !ref_plane_psi ||
        !ref_beacon || !ref_draw_object_x || !ref_draw_object_y || !ref_draw_object_z ||
        !ref_draw_object_psi || !ref_total_running_time_sec || !ref_acf_icao || !ref_acf_descrip ||
        !ref_acf_cg_y || !ref_acf_cg_z)
        return 0;


    /* Published Datarefs */
    ref_vert     =floatref("marginal.org.uk/autogate/vert", getgatefloat, &vert);
    ref_lat      =floatref("marginal.org.uk/autogate/lat",  getgatefloat, &lat);
    ref_moving   =floatref("marginal.org.uk/autogate/moving", getgatefloat, &moving);

    ref_status   =  intref("marginal.org.uk/dgs/status",    getdgsint, &status);
    ref_icao  =intarrayref("marginal.org.uk/dgs/icao",      getdgsicao, icao);
    ref_id1      =  intref("marginal.org.uk/dgs/id1",       getdgsint, &id1);
    ref_id2      =  intref("marginal.org.uk/dgs/id2",       getdgsint, &id2);
    ref_id3      =  intref("marginal.org.uk/dgs/id3",       getdgsint, &id3);
    ref_id4      =  intref("marginal.org.uk/dgs/id4",       getdgsint, &id4);
    ref_lr       =  intref("marginal.org.uk/dgs/lr",        getdgsint, &lr);
    ref_track    =  intref("marginal.org.uk/dgs/track",     getdgsint, &track);
    ref_azimuth  =floatref("marginal.org.uk/dgs/azimuth",   getdgsfloat, &azimuth);
    ref_distance =floatref("marginal.org.uk/dgs/distance",  getdgsfloat, &distance);
    ref_distance2=floatref("marginal.org.uk/dgs/distance2", getdgsfloat, &distance2);

    return 1;
}

static void newplane(void)
{
    char acf_descrip[129] = {0};
    char acf_icao[41] = {0};
    int i;

    resetidle();
    acf_descrip[128]=0;		/* Not sure if XPLMGetDatab NULL terminates */
    acf_icao[40]=0;		/* Not sure if XPLMGetDatab NULL terminates */

    /* Find ICAO code */
    plane_type=15;	/* unknown */
    if (ref_acf_icao!=NULL && XPLMGetDatab(ref_acf_icao, acf_icao, 0, 40))
        for (i=0; i<(int)(sizeof(icaodb)/sizeof(icao_t)); i++)
            if (!strncmp(acf_icao, icaodb[i].key, strlen(icaodb[i].key)))
            {
                plane_type=icaodb[i].type;
                break;
            }

    if (ref_acf_door_x && ref_acf_door_y && ref_acf_door_z)
    {
        door_x=XPLMGetDataf(ref_acf_door_x);	/* 0 if unset */
        door_y=XPLMGetDataf(ref_acf_door_y);
        door_z=XPLMGetDataf(ref_acf_door_z);
    }
    else
        door_x=door_y=door_z=0;

    if (!isfinite(door_x) || !isfinite(door_y) || !isfinite(door_z))
        door_x=door_y=door_z=0;

    if ((!door_x || plane_type==15) && XPLMGetDatab(ref_acf_descrip, acf_descrip, 0, 128))
        /* Try descriptions */
        for (i=0; i<(int)(sizeof(planedb)/sizeof(db_t)); i++)
            if (strstr(acf_descrip, planedb[i].key) && (door_x || planedb[i].lat))
            {
                if (plane_type==15)
                    plane_type=planedb[i].type;
                if (!door_x)
                {
                    door_x = F2M * planedb[i].lat;
                    door_y = F2M * (planedb[i].vert - XPLMGetDataf(ref_acf_cg_y));	/* Adjust relative to static cog */
                    door_z = F2M * (planedb[i].lng  - XPLMGetDataf(ref_acf_cg_z));	/* Adjust relative to static cog */
                }
                break;
            }

    if (!door_x)
    {
        state = IDLE;
        icao[0]=icao[1]=icao[2]=icao[3]=0;
    }
    else
    {
        int i;
        state = IDLE;  /* Never reposition the aircraft. Acquire on the next object read. */

        if (isupper((unsigned char)acf_icao[0]) || isdigit((unsigned char)acf_icao[0]))
            /* DGS objects fall back to using id1-4 datarefs if first character of ICAO field is null */
            for (i=0; i<4; i++)
                icao[i] = (isupper((unsigned char)acf_icao[i]) || isdigit((unsigned char)acf_icao[i])) ? acf_icao[i] : ' ';
        else
            /* Display canonical ICAO type */
            for (i=0; i<4; i++)
                icao[i] = canonical[plane_type][i];
    }
}

static void resetidle(void)
{
    state=IDLE;
    gate_x=gate_y=gate_z=gate_h=gate_update=0;
    gate_autogate=0;
    dgs_x=dgs_y=dgs_z=0;
    last_gate_x = last_gate_y = last_gate_z = last_gate_update = 0;
    last_dgs_x = last_dgs_y = last_dgs_z = last_dgs_update = 0;
    vert=lat=moving=0;
    status=id1=id2=id3=id4=lr=track=0;
    azimuth=distance=distance2=0;
    last_gate_valid = last_dgs_valid = gate_valid = dgs_valid = 0;
    stopalert();

    running_state = beacon_last_pos = XPLMGetDatai(ref_beacon);
    beacon_on_ts = beacon_off_ts = -10.0;
}

static int check_running()
{
    float now = XPLMGetDataf(ref_total_running_time_sec);

    /* when checking the beacon guard against power transition when switching
       to the APU generator (e.g. for the ToLiss fleet.
       Report only state transitions when the new state persisted for 3 seconds */
    int beacon = XPLMGetDatai(ref_beacon);
    if (beacon) {
        if (! beacon_last_pos) {
            beacon_on_ts = now;
            beacon_last_pos = 1;
        } else if (now > beacon_on_ts + 3.0)
            running_state = 1;
    } else {
        if (beacon_last_pos) {
            beacon_off_ts = now;
            beacon_last_pos = 0;
        } else if (now > beacon_off_ts + 3.0)
            running_state = 0;
   }

   return running_state;
}

static float getgatefloat(XPLMDataRef inRefcon)
{
    float now;
    float plane_x, plane_z;
    float object_x, object_y, object_z, object_h;
    float local_x, local_y, local_z;

    if (!guard_context()) return 0;
    now = XPLMGetDataf(ref_total_running_time_sec);
    object_x = XPLMGetDataf(ref_draw_object_x);
    object_y = XPLMGetDataf(ref_draw_object_y);
    object_z = XPLMGetDataf(ref_draw_object_z);

    object_h = remainderf(XPLMGetDataf(ref_draw_object_psi), 360.0f) * D2R;
    if (!isfinite(object_x) || !isfinite(object_y) || !isfinite(object_z) || !isfinite(object_h)) return 0;
    if (last_gate_valid && last_gate_update==now && last_gate_x==object_x && last_gate_y==object_y && last_gate_z==object_z && last_gate_h==object_h)
    {
        /* Same frame and object as last calculation */
        if (gate_valid && gate_x==object_x && gate_y==object_y && gate_z==object_z && gate_h==object_h && (float*)inRefcon==&lat) gate_autogate = -1;
        return (gate_valid && gate_x==object_x && gate_y==object_y && gate_z==object_z && gate_h==object_h) ? *(float*)inRefcon : 0;
    }
    else
    {
        last_gate_valid = 1;
        last_gate_h = object_h;
        last_gate_update = now;
        last_gate_x = object_x;
        last_gate_y = object_y;
        last_gate_z = object_z;
    }

    if (gate_valid && (gate_x!=object_x || gate_y!=object_y || gate_z!=object_z || gate_h!=object_h))
    {
        /* We're tracking and it's not by this gate */

        if (now-gate_update > POLLTIME)
        {
            /* We haven't seen our gate in a while - check we're still in range in case we've been moved across the airport */
            localpos(gate_x, gate_y, gate_z, gate_h, &local_x, &local_y, &local_z);
            if (fabsf(local_x)>CAP_X || local_z<DGS_Z || local_z>CAP_Z)
                resetidle();	/* Just gone out of range of the tracking gate */
                /* Fall through */
            else
                return 0;
        }
        return 0;
    }

    plane_x=XPLMGetDataf(ref_plane_x);
    plane_z=XPLMGetDataf(ref_plane_z);

    if (((object_x-plane_x) * (object_x-plane_x) + (object_z-plane_z) * (object_z-plane_z)) > (CAP_Z * CAP_Z) ||
        localpos(object_x, object_y, object_z, object_h, &local_x, &local_y, &local_z) ||
        fabsf(local_x)>CAP_X || local_z<DGS_Z || local_z>CAP_Z)
    {
        /* Not in range of this gate */

        if (gate_valid && gate_x==object_x && gate_y==object_y && gate_z==object_z && gate_h==object_h)
            resetidle();	/* Just gone out of range of the tracking gate */


        return 0;
    }

    /* In range of this gate */

    if (!gate_valid || gate_x!=object_x || gate_y!=object_y || gate_z!=object_z || gate_h!=object_h)
    {
        /* Just come into range */

        if (!door_x)
        {
            state = IDFAIL;
        }
        else
        {
            /* Approaching gate */
            state = TRACK;
        }
        gate_valid = 1;
        gate_x=object_x;
        gate_y=object_y;
        gate_z=object_z;
        gate_h=object_h;

        if ((float*)inRefcon == &lat)	/* Standalone DGS dummy gate only uses vert */
            gate_autogate = -1;		/* Relies on lat occurring in the .obj file before vert */
    }

    if ((float*)inRefcon==&lat) gate_autogate = -1;
    gate_update = now;
    updaterefs(now, local_x, local_y, local_z);
    return *(float*)inRefcon;
}


static int getdgs(void)
{
    float now, object_x, object_y, object_z;
    float local_x, local_y, local_z;

    if (!guard_context() || !gate_valid || state <= IDLE) return 0;	/* Only interested in DGSs if we're in range of a gate */

    now = XPLMGetDataf(ref_total_running_time_sec);
    object_x = XPLMGetDataf(ref_draw_object_x);
    object_y = XPLMGetDataf(ref_draw_object_y);
    object_z = XPLMGetDataf(ref_draw_object_z);

    float object_h = remainderf(XPLMGetDataf(ref_draw_object_psi), 360.0f) * D2R;
    if (!isfinite(object_x) || !isfinite(object_y) || !isfinite(object_z) || !isfinite(object_h)) return 0;
    if (last_dgs_valid && last_dgs_update==now && last_dgs_x==object_x && last_dgs_y==object_y && last_dgs_z==object_z && last_dgs_h==object_h)
    {
        /* Same frame and object as last calculation */
        return (dgs_valid && dgs_x==object_x && dgs_y==object_y && dgs_z==object_z && dgs_h==object_h);
    }
    else
    {
        last_dgs_valid = 1;
        last_dgs_h = object_h;
        last_dgs_update = now;
        last_dgs_x = object_x;
        last_dgs_y = object_y;
        last_dgs_z = object_z;
    }

    if (!dgs_valid)
    {
        /* Haven't yet identified the active dgs */
        float x, z;
        float gate_hcos, gate_hsin;


        /* Check DGS is pointing in the same direction as the gate, and within desired radius */
        if (fabsf(remainderf(object_h - gate_h, 2.0f * (float)M_PI)) <= DGS_H &&
            ((object_x-gate_x) * (object_x-gate_x) + (object_z-gate_z) * (object_z-gate_z)) <= (DGS_Z * DGS_Z))
        {
            /* Location of this DGS in the active gate's space */
            gate_hcos = cosf(gate_h);
            gate_hsin = sinf(gate_h);
            x = gate_hcos*(object_x-gate_x) + gate_hsin*(object_z-gate_z);
            z = gate_hcos*(object_z-gate_z) - gate_hsin*(object_x-gate_x);

            if (fabsf(x)<=DGS_X && z<=0 && z>=DGS_Z)
            {
                dgs_valid=1;
                dgs_h=object_h;
                dgs_x=object_x;
                dgs_y=object_y;
                dgs_z=object_z;
            }
            else
                return 0;
        }
        else
            return 0;
    }
    else if (dgs_x!=object_x || dgs_y!=object_y || dgs_z!=object_z || dgs_h!=object_h)
        /*  Have identified the active dgs and this isn't it */
        return 0;

    /* Re-calculate plane location - can't rely on values from getgate() since that will not be being called if gate no longer in view */
    localpos(gate_x, gate_y, gate_z, gate_h, &local_x, &local_y, &local_z);

    updaterefs(now, local_x, local_y, local_z);
    return -1;
}

static float getdgsfloat(XPLMDataRef inRefcon)
{
    return getdgs() ? *(float*)inRefcon : 0;
}

static int getdgsint(XPLMDataRef inRefcon)
{
    return getdgs() ? *(int*)inRefcon : 0;
}

static int getdgsicao(XPLMDataRef inRefcon, int *outValues, int inOffset, int inMax)
{
    int i;
    (void)inRefcon;

    if (outValues==NULL)
        return 4;
    else if (inMax<=0 || inOffset<0 || inOffset>=4)
        return 0;

    if (inMax > 4-inOffset)
        inMax = 4-inOffset;

    /* We get called a lot, so don't bother checking for updated values */
    if (!getdgs() || state != TRACK) /* ICAO must belong to this drawn DGS too. */
        for (i=0; i<inMax; outValues[i++] = 0);
    else
        for (i=0; i<inMax; i++) outValues[i] = icao[inOffset+i];

    return inMax;
}


/* Calculate location of plane's centreline opposite door in this object's space */
static int localpos(float object_x, float object_y, float object_z, float object_h, float *local_x, float *local_y, float *local_z)
{
    float plane_x, plane_y, plane_z, plane_h;
    float x, y, z;
    float object_hcos, object_hsin;

    plane_x=XPLMGetDataf(ref_plane_x);
    plane_y=XPLMGetDataf(ref_plane_y);
    plane_z=XPLMGetDataf(ref_plane_z);
    plane_h=XPLMGetDataf(ref_plane_psi) * D2R;

    /* Location of plane's centreline opposite door */
    /* Calculation assumes plane is horizontal */
    x=plane_x-door_z*sinf(plane_h);
    y=plane_y+door_y;
    z=plane_z+door_z*cosf(plane_h);

    /* Location of centreline opposite door in this gate's space */
    object_hcos = cosf(object_h);
    object_hsin = sinf(object_h);
    *local_x=object_hcos*(x-object_x)+object_hsin*(z-object_z);
    *local_y=y-object_y;
    *local_z=object_hcos*(z-object_z)-object_hsin*(x-object_x);

    return 0;	/* Return value has no meaning */
}


/* Update published data used by gate and dgs */
static void updaterefs(float now, float local_x, float local_y, float local_z)
{
    int locgood=(fabsf(local_x)<=AZI_X && fabsf(local_z)<=GOOD_Z);
    int running = check_running();

    status=id1=id2=id3=id4=lr=track=0;
    azimuth=distance=distance2=0;

    switch (state)
    {
    case IDFAIL:
        lr=3;	/* Stop */
        status=5;
        break;

    case TRACK:
        if (locgood)
        {
            state=GOOD;
            timestamp=now;
        }
        else if (local_z<-GOOD_Z)
            state=BAD;
        else
        {
            status=1;	/* plane id */
            if (plane_type<4)
                id1=plane_type+1;
            else if (plane_type<8)
                id2=plane_type-3;
            else if (plane_type<12)
                id3=plane_type-7;
            else
                id4=plane_type-11;
            if (local_z-GOOD_Z > AZI_Z ||
                fabsf(local_x) > AZI_X)
                track=1;	/* lead-in only */
            else
            {
                distance=((float)((int)((local_z - GOOD_Z)*2))) / 2;
                azimuth=((float)((int)(local_x*2))) / 2;
                if (azimuth>4)	azimuth=4;
                if (azimuth<-4) azimuth=-4;
                if (azimuth<=-0.5f)
                    lr=1;
                else if (azimuth>=0.5f)
                    lr=2;
                else
                    lr=0;
                if (local_z-GOOD_Z <= REM_Z/2)
                {
                    track=3;
                    distance2=distance;
                }
                else
                {
                    if (local_z-GOOD_Z > REM_Z)
                        /* azimuth only */
                        distance=REM_Z;
                    track=2;
                    distance2=distance - REM_Z/2;
                }
            }
        }
        break;

    case GOOD:
        if (!locgood)
            state=TRACK;
        else if (running)
        {
            /* Stop */
            lr=3;
            status=2;
        }
        else
        {
            state=ENGAGE;
            timestamp=now;
        }
        break;

    case BAD:
        if (local_z>=-GOOD_Z)
            state=TRACK;
        else
        {
            /* Too far */
            lr=3;
            status=4;
        }
        break;

    case ENGAGE:
        lr=3;
        if (running)
        {
            /* abort - reverse animation */
            state=DISENGAGE;
            timestamp=now-(timestamp+WAITTIME+DURATION-now);
        }
        else if (now>timestamp+WAITTIME+DURATION)
            state=DOCKED;
        else if (now>timestamp+WAITTIME)
        {
            float ratio=(now-(timestamp+WAITTIME))/DURATION;
            status=3;	/* OK */
            lat =(door_x-OBJ_X) * ratio;
            vert=(local_y-OBJ_Y) * ratio;
            if (!moving && gate_autogate) playalert();
            moving=1;
        }
        else
            status=2;	/* Stop */
        break;

    case DOCKED:
        /* Blank */
        if (running)
        {
            state=DISENGAGE;
            timestamp=now;
        }
        else
        {
            lat =door_x-OBJ_X;
            vert=local_y-OBJ_Y;
            moving=0;
            stopalert();
        }
        break;

    case DISENGAGE:
        /* Blank */
        if (now>timestamp+DURATION)
        {
            state=DISENGAGED;
            lat=vert=moving=0;
            stopalert();
        }
        else
        {
            float ratio=1 - (now-timestamp)/DURATION;
            lat =(door_x-OBJ_X) * ratio;
            vert=(local_y-OBJ_Y) * ratio;
            if (!moving && gate_autogate) playalert();
            moving=1;
        }
        break;

    case DISENGAGED:
        /* Blank */
        if (local_z-GOOD_Z > AZI_Z || fabsf(local_x) > AZI_X)
            /* Go back to lead-in */
            state=TRACK;
        break;

    default:
        /* Shouldn't be here if state<=IDLE */
        assert(0);
    }
}

static XPLMDataRef floatref(char *inDataName, XPLMGetDataf_f inReadFloat, float *inRefcon)
{
    return XPLMRegisterDataAccessor(inDataName, xplmType_Float, 0, NULL, NULL, inReadFloat, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, inRefcon, 0);
}

static XPLMDataRef intref(char *inDataName, XPLMGetDatai_f inReadInt, int *inRefcon)
{
    return XPLMRegisterDataAccessor(inDataName, xplmType_Int, 0, inReadInt, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, inRefcon, 0);
}

static XPLMDataRef intarrayref(char *inDataName, XPLMGetDatavi_f inReadIntArray, int *inRefcon)
{
    return XPLMRegisterDataAccessor(inDataName, xplmType_IntArray, 0, NULL, NULL, NULL, NULL, NULL, NULL, inReadIntArray, NULL, NULL, NULL, NULL, NULL, inRefcon, 0);
}



/* openSAM host integration. No separate plugin entry points or scenery scanner. */
#include "audio.h"

static XPLMDataRef origin_lat, origin_lon;
static int initialized, service_registered, service_suspended, context_valid;
static double context_lat, context_lon;
static float context_time, range_check_time;

struct PublishedRef { const char *name; XPLMDataRef *ref; };
static const struct PublishedRef published[] = {
    {"marginal.org.uk/autogate/vert", &ref_vert},
    {"marginal.org.uk/autogate/lat", &ref_lat},
    {"marginal.org.uk/autogate/moving", &ref_moving},
    {"marginal.org.uk/dgs/status", &ref_status},
    {"marginal.org.uk/dgs/icao", &ref_icao},
    {"marginal.org.uk/dgs/id1", &ref_id1},
    {"marginal.org.uk/dgs/id2", &ref_id2},
    {"marginal.org.uk/dgs/id3", &ref_id3},
    {"marginal.org.uk/dgs/id4", &ref_id4},
    {"marginal.org.uk/dgs/lr", &ref_lr},
    {"marginal.org.uk/dgs/track", &ref_track},
    {"marginal.org.uk/dgs/azimuth", &ref_azimuth},
    {"marginal.org.uk/dgs/distance", &ref_distance},
    {"marginal.org.uk/dgs/distance2", &ref_distance2}
};

static int contains_autogate(const char *text)
{
    char lower[256];
    size_t i;
    for (i=0; i<sizeof(lower)-1 && text[i]; ++i)
        lower[i] = (char)tolower((unsigned char)text[i]);
    lower[i] = 0;
    return strstr(lower, "autogate") != NULL;
}

static int conflict(void)
{
    int i;
    for (i=0; i<XPLMCountPlugins(); ++i) {
        XPLMPluginID id = XPLMGetNthPlugin(i);
        char name[256] = {0}, signature[256] = {0};
        if (id == XPLMGetMyID() || id == XPLM_NO_PLUGIN_ID) continue;
        XPLMGetPluginInfo(id, name, NULL, signature, NULL);
        /* Include disabled plugins: their datarefs may still be registered. */
        if (contains_autogate(name) || contains_autogate(signature)) return 1;
    }
    for (i=0; i<(int)(sizeof(published)/sizeof(published[0])); ++i) {
        XPLMDataRef found = XPLMFindDataRef(published[i].name);
        /* SDK handles survive unregistration as orphans. Their existence alone
         * must not block re-enable. Ownership can also change without a handle
         * changing when a different provider re-registers the same name. */
        if (found && XPLMIsDataRefGood(found)) {
            XPLMDataRefInfo_t info = {0};
            info.structSize = sizeof(info);
            XPLMGetDataRefInfo(found, &info);
            if (found != *published[i].ref || info.owner != XPLMGetMyID()) return 1;
        }
    }
    return 0;
}

static void unpublish(void)
{
    size_t i;
    for (i=0; i<sizeof(published)/sizeof(published[0]); ++i) {
        if (*published[i].ref) {
            XPLMDataRefInfo_t info = {0};
            info.structSize = sizeof(info);
            XPLMGetDataRefInfo(*published[i].ref, &info);
            /* A late provider may have taken over this same SDK handle. */
            if (info.owner == XPLMGetMyID()) XPLMUnregisterDataAccessor(*published[i].ref);
        }
        *published[i].ref = NULL;
    }
}

/* Bounded cache: exactly one gate, one DGS, and one last-read pose per kind.
 * Check origin on every read, including the first draw after a frame shift.
 * Check range once per timestamp, also from the flight loop when not in view. */
static int guard_context(void)
{
    float t, x, y, z;
    double latitude, longitude;
    if (!ag_host_operational() || !initialized || state == DISABLED) return 0;
    t = XPLMGetDataf(ref_total_running_time_sec);
    latitude = XPLMGetDatad(origin_lat);
    longitude = XPLMGetDatad(origin_lon);
    if (!isfinite(t) || !isfinite(latitude) || !isfinite(longitude)) return 0;
    if (!context_valid || latitude != context_lat || longitude != context_lon || t < context_time) {
        resetidle();
        context_valid = 1;
        range_check_time = t - 1;
    }
    context_lat = latitude;
    context_lon = longitude;
    context_time = t;
    if (range_check_time != t) {
        range_check_time = t;
        if (!isfinite(XPLMGetDataf(ref_plane_x)) || !isfinite(XPLMGetDataf(ref_plane_y)) ||
            !isfinite(XPLMGetDataf(ref_plane_z)) || !isfinite(XPLMGetDataf(ref_plane_psi))) {
            resetidle();
            return 0;
        }
        if (gate_valid) {
            localpos(gate_x, gate_y, gate_z, gate_h, &x, &y, &z);
            if (fabsf(x)>CAP_X || z<DGS_Z || z>CAP_Z) resetidle();
        }
    }
    return 1;
}

/* May run inside the service callback: retain its SDK registration here.
 * Returning zero suspends it; only the outer plugin lifecycle unregisters it. */
static void deactivate(void)
{
    ag_audio_stop();
    if (initialized) resetidle();
    state = DISABLED;
    initialized = context_valid = 0;
    unpublish();
}

static float service(float elapsed, float elapsed_loop, int counter, void *refcon)
{
    static int plugin_count = -1;
    static float conflict_check_time;
    float t = initialized ? XPLMGetDataf(ref_total_running_time_sec) : 0;
    int count = XPLMCountPlugins();
    (void)elapsed; (void)elapsed_loop; (void)counter; (void)refcon;
    if (!ag_host_operational()) {
        deactivate();
        service_suspended = 1;
        return 0;
    }
    /* This first runs after plugin startup, so either load order is safe. */
    if ((!initialized || count != plugin_count || t < conflict_check_time || t >= conflict_check_time+1) && conflict()) {
        XPLMDebugString("openSAM AutoGate: conflict with separate plugin or foreign datarefs; compatibility disabled until re-enable.\n");
        deactivate();
        service_suspended = 1;
        return 0;
    }
    if (!initialized || count != plugin_count || t < conflict_check_time || t >= conflict_check_time+1) {
        plugin_count = count;
        conflict_check_time = t;
    }
    if (!initialized) {
        initialized = 1;
        newplane();
        XPLMDebugString("openSAM AutoGate: compatibility active (AutoGate 2ad63d4).\n");
    }
    if (guard_context() && gate_valid) {
        float x, y, z;
        /* Animation and beacon debounce must progress while objects are culled.
         * The inherited state machine settles a transition on its next tick. */
        localpos(gate_x, gate_y, gate_z, gate_h, &x, &y, &z);
        updaterefs(XPLMGetDataf(ref_total_running_time_sec), x, y, z);
        last_gate_valid = last_dgs_valid = 0;
    }
    {
        float x=0, y=0, z=0;
        int motion = ag_compat_motion(&x, &y, &z);
        ag_audio_update(x, y, z, motion);
    }
    return 0.1f;
}

void ag_compat_enable(void)
{
    size_t i;
    if (service_registered && !service_suspended) return;
    if (service_registered) ag_compat_disable();
    if (!ag_host_operational()) return;
    /* XPluginEnable runs after all plugins are loaded. Publish animation refs
     * here, before the sim resolves the OBJ bindings, not in the flight loop.
     * Do not read aircraft/scenery values until the deferred service. */
    if (conflict()) {
        XPLMDebugString("openSAM AutoGate: separate plugin or foreign datarefs present; compatibility not registered.\n");
        return;
    }
    origin_lat = XPLMFindDataRef("sim/flightmodel/position/lat_ref");
    origin_lon = XPLMFindDataRef("sim/flightmodel/position/lon_ref");
    if (!origin_lat || !origin_lon || !initialize()) {
        XPLMDebugString("openSAM AutoGate: required simulator datarefs unavailable; compatibility disabled.\n");
        ag_compat_disable();
        return;
    }
    for (i=0; i<sizeof(published)/sizeof(published[0]); ++i) {
        if (!*published[i].ref) {
            XPLMDebugString("openSAM AutoGate: dataref registration failed; rolled back.\n");
            ag_compat_disable();
            return;
        }
    }
    context_valid = 0;
    service_registered = 1;
    service_suspended = 0;
    XPLMRegisterFlightLoopCallback(service, -1, NULL);
}

void ag_compat_disable(void)
{
    deactivate();
    if (service_registered) XPLMUnregisterFlightLoopCallback(service, NULL);
    service_registered = service_suspended = 0;
}

void ag_compat_stop(void) { ag_compat_disable(); }

void ag_compat_message(long message, void *parameter)
{
    if (!initialized) return;
    if ((message == XPLM_MSG_PLANE_LOADED && parameter == NULL) ||
        message == XPLM_MSG_AIRPORT_LOADED) {
        context_valid = 0;
        newplane();
    } else if (message == XPLM_MSG_SCENERY_LOADED) {
        /* Also sent for ordinary background tile streaming. Keep the active
         * physical bridge; airport/aircraft/origin/range changes retire it. */
        last_gate_valid = last_dgs_valid = 0;
    }
}

int ag_compat_motion(float *x, float *y, float *z)
{
    if (!guard_context() || !gate_valid || !gate_autogate || !moving) return 0;
    *x = gate_x + (OBJ_X + lat)*cosf(gate_h);
    *y = gate_y + OBJ_Y + vert;
    *z = gate_z + (OBJ_X + lat)*sinf(gate_h);
    return 1;
}

int ag_compat_guidance_stop(float nosewheel_z, float *x, float *z, float *heading)
{
    /* A bridge alone must not suppress useful generated guidance. */
    if (!guard_context() || !gate_valid || !dgs_valid || !door_x || !isfinite(nosewheel_z)) return 0;
    *x = gate_x + (door_z + nosewheel_z) * sinf(gate_h);
    *z = gate_z - (door_z + nosewheel_z) * cosf(gate_h);
    *heading = gate_h / D2R;
    return 1;
}
