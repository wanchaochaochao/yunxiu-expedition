#pragma once
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

// Stable C handles. Counts are elements (not bytes). +Y up, +Z forward, metres.
// Local TRS = T.xyz, Q.xyzw, S.xyz. Matrices are affine, column-major.
// Row = rest TRS, parent-to-joint-parent prefix mat4, inverse bind mat4.
// Keep the original joint order. Parents are indices or -1; arbitrary order allowed.
enum { CM_ABI = 1, CM_TRS = 10, CM_ROW = 42, CM_MATRIX = 16, CM_MAX_JOINTS = 65536 };
typedef struct cm_asset cm_asset;
typedef struct cm_instance cm_instance;
typedef struct cm_clip cm_clip;
enum { CM_TRANSLATION = 0, CM_ROTATION = 1, CM_SCALE = 2, CM_STEP = 0, CM_LINEAR = 1 };
uint32_t cm_abi(void);
cm_asset* cm_asset_create(const int32_t* parents, uint32_t count, const double* rows,
                          uint32_t row_doubles);
void cm_asset_destroy(cm_asset* asset);
// Assets are copied once. Instances retain a shared immutable reference.
cm_instance* cm_instance_create(const cm_asset* asset);
void cm_instance_destroy(cm_instance* actor);
uint32_t cm_joint_count(const cm_instance* actor);
// One writer thread per instance. Invalid input returns 0 without committing.
int cm_set_pose(cm_instance* actor, const double* root, uint32_t root_doubles,
                const double* local, uint32_t local_doubles);
void cm_reset(cm_instance* actor);
// Read-only views, valid until next update or destruction. World-space palette
// already includes root. Local TRS excludes root. No implicit per-eye update.
const double* cm_root(const cm_instance* actor);
const double* cm_local(const cm_instance* actor);
const float* cm_matrices(cm_instance* actor);
// Tracks are copied at import. Sampling preserves the independent scene root.
// Seconds must be finite and non-negative. The clip can only target its asset.
cm_clip* cm_clip_create(const cm_asset* asset);
void cm_clip_destroy(cm_clip* clip);
int cm_clip_add(cm_clip* clip, uint32_t joint, uint32_t path, uint32_t interpolation,
                const double* times, uint32_t key_count, const double* values, uint32_t length);
double cm_clip_duration(const cm_clip* clip);
int cm_clip_sample(const cm_clip* clip, cm_instance* actor, double seconds, int loop);
#ifdef __cplusplus
}
#endif
