#ifndef FABS_PARCOOL_API_H
#define FABS_PARCOOL_API_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Windows x64. Resolve these names only on a referenced, already loaded DLL.
 * Keep the reference alive for every use of its table and functions. */
#define PARCOOL_API_VERSION 1u
#define PARCOOL_GET_API_SYMBOL "fABsParcool_GetApi"
#define PARCOOL_VETO_SYMBOL "fABsParcool_VetoV1"
#define PARCOOL_SAMPLE_BODY_SYMBOL "fABsParcool_SampleBodyV1"
#define PARCOOL_BODY_FLOATS 48u

/* Optional third-person pose sampler. Supply two separate arrays of 48 floats.
 * Each uses root, waist, body, head, right arm, left arm, right leg, left leg.
 * For each joint use raw Bedrock XYZ position then XYZ rotation in degrees.
 * Return 1 replaces live with a blended pose. Return 0 leaves live untouched.
 * Only the renderer that already owns the draw may apply the result. */
typedef uint32_t (*ParcoolSampleBodyFnV1)(
    uint32_t slot, uint64_t actor, int32_t tick, int32_t dimension, float alpha,
    float const* rest, float* live, uint32_t count
);

typedef struct ParcoolStateV1 {
    uint32_t structSize; /* Set to sizeof(ParcoolStateV1) before reading. */
    uint32_t apiVersion;
    uint64_t actor;      /* Local Bedrock actor runtime ID. */
    uint32_t running;    /* ParCool Fast Run, independent of vanilla sprint. */
    uint32_t fastSwimming;
    float    stamina;
    float    maximum;
    uint32_t exhausted;
    uint32_t reserved;
} ParcoolStateV1;

typedef struct ParcoolApiV1 {
    uint32_t structSize;
    uint32_t apiVersion;
    /* Read a copy. Actor zero selects the published local actor. A return of
     * zero means no matching snapshot or an invalid output buffer. */
    uint32_t (*readState)(uint64_t actor, ParcoolStateV1* out);
    /* Opt a provider DLL into discovery with its own HMODULE and 1. Withdraw
     * with 0 before unloading. Returns 1 on success. Do not call in DllMain. */
    uint32_t (*setProvider)(void* module, uint32_t enabled);
} ParcoolApiV1;

typedef ParcoolApiV1 const* (*ParcoolGetApiFn)(uint32_t version);
typedef uint32_t (*ParcoolVetoFnV1)(uint64_t actor);

/* Exported by fABsParcool.dll. Unknown versions return NULL. */
#if defined(PARCOOL_API_EXPORTS)
__declspec(dllexport)
#endif
ParcoolApiV1 const* fABsParcool_GetApi(uint32_t version);

/* Optional export of an opted-in provider DLL, resolved by PARCOOL_VETO_SYMBOL.
 * Return 1 to hold back every ParCool action and key for this actor, 0
 * otherwise. Actions already running end.
 * It must be a fast thread-safe read. Never throw or retain game pointers. */
#if defined(PARCOOL_VETO_EXPORTS)
__declspec(dllexport)
#endif
uint32_t fABsParcool_VetoV1(uint64_t actor);

#ifdef __cplusplus
}
#endif
#endif
