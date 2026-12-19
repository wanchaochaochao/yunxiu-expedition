#pragma once
#include "core/character_module.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct cm_r18 cm_r18;
enum { CM_R18_ABI = 1, CM_R18_JOINTS = 72, CM_R18_POSE_JOINTS = 66, CM_R18_STATUS = 13 };
enum { CM_R18_IDLE, CM_R18_WALK, CM_R18_TURN, CM_R18_COORDINATION, CM_R18_ORBITAL, CM_R18_SHOWCASE,
       CM_R19_WALK_TURN, CM_R19_SWEEP, CM_R19_CLEAVE, CM_R19_RISE, CM_R19_COMBO, CM_R19_VORTEX, CM_R19_HEAVY, CM_R19_TEMPEST };
// The seven procedural sequences require R19 with overlay and desired kit 2.
// During these sequences status[13..15] are seconds, progress, ribbon intensity.
// Vortex uses status[16] for normalized thrust, Heavy and Tempest for the animation
// envelope (including early exits). Both require a 9-value left-front bind.
enum { CM_R19_STATUS = 32 };
uint32_t cm_r18_abi(void);

// Borrows an exclusive sampling instance and three clips from its asset.
// Destroy this profile before destroying the clips or the instance.
// World position in metres, yaw in radians, uniform scale in metres / GLB unit.
cm_r18* cm_r18_create(cm_instance* actor, const cm_clip* idle, const cm_clip* coordination,
                      const cm_clip* orbital, double x, double y, double z, double yaw, double scale);
// Same lifetime and commands as R18. The fourth clip is the authored route,
// independent of interactive navigation. The optional upper-body clips use
// this same actor's asset and include their own bind values for sparse tracks.
cm_r18* cm_r19_create(cm_instance* actor, const cm_clip* idle, const cm_clip* coordination,
                      const cm_clip* orbital, const cm_clip* walk_turn,
                      double x, double y, double z, double yaw, double scale);
int cm_r19_overlay(cm_r18* profile, const cm_clip* idle, const cm_clip* coordination,
                   const cm_clip* orbital, const cm_clip* walk_turn);
// Submit before each step. Bits 1/2/4 = viewer / left / right grip in the
// same XR space (metres, +Y up, -Z forward). 3 x [xyz, xyzw] are copied.
// Mask zero reports tracking loss. Recenter captures the next viewer origin
// and yaw. Reset clears both tracking and calibration. R19 only.
enum { CM_R19_VIEWER = 1, CM_R19_LEFT = 2, CM_R19_RIGHT = 4, CM_R19_INPUT = 21 };
int cm_r19_track(cm_r18* profile, uint32_t mask, const double* poses, uint32_t doubles);
void cm_r19_recenter(cm_r18* profile);
// For kit 2 only. Supply the prop contact centre and orientation [xyz, xyzw]
// in the authored right hand's local rig units. Local -Y is the visual axis.
// CM_R19_RIGHT (default) or CM_R19_LEFT selects the positive input endpoint.
// Optional extended 9-value bind appends the displayed front hand (2=L,
// 4=R) and the distance from the contact centre to the far edge, in rig
// units. Supply the original right-local frame either way. A left-front
// renderer mirrors local X and quaternion Y,Z and parents to hand_L.
// Binding and input order persist across reset. No mesh data is retained.
int cm_r19_pair_bind(cm_r18* profile, const double* frame, uint32_t doubles);
int cm_r19_set_lead(cm_r18* profile, int hand);
// 0..1, optional renderer emission from measured paired motion only.
double cm_r19_trail(const cm_r18* profile);
// Optional procedural booster intensity, already weighted on interruption.
double cm_r19_boost(const cm_r18* profile);
void cm_r18_destroy(cm_r18* profile);
int cm_r18_move_to(cm_r18* profile, double x, double z);
int cm_r18_play(cm_r18* profile, int action);
void cm_r18_stop(cm_r18* profile);
void cm_r18_reset(cm_r18* profile);
int cm_r18_showcase(cm_r18* profile);
// 0 removes the presentation layer. 1 and 2 copy 66 parent-local TRS rows.
int cm_r18_set_kit(cm_r18* profile, int id, const double* pose, uint32_t doubles);
// Step once per frame (0..60 seconds). cm_local, cm_root and cm_matrices on
// the original instance now reflect the final pose. Both eyes share this pose.
int cm_r18_step(cm_r18* profile, double dt);
// Stable view until destroy. x, y, z, yaw, state, hasTarget, targetX, targetZ,
// currentKit, reveal, glow, showing (includes pending), desiredKit.
// R19 appends clip seconds, step phase, swing (+1 L / -1 R / 0), step seconds,
// two procedural contacts (newest first) and a contact count since reset.
// Each contact: world x, z, age in seconds (-1 unused), signed power (heel
// negative), forward x, forward z, side. Baked clips carry their own events.
const double* cm_r18_status(const cm_r18* profile);
#ifdef __cplusplus
}
#endif
