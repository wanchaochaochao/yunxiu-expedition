layout(set=0,binding=0,std140) uniform Data {
    mat4 vp[2];
    vec4 eye; // xyz, cinematic clock
    vec4 mech; // xyz, impact age or launch time
    vec4 globe; // direction to center, sine of apparent half-angle
    vec4 space; // altitude blend, distant world flag, jump strength, atmospheric entry
    vec4 light; // longitude, ignition, transfer environment (city, port, training), albedo mip
    vec4 flight; // altitude, speed, heading, pitch
    vec4 pilot; // power, ignition, warning, phase time
    vec4 controls; // platform yaw, swivel, mission phase, combat
    vec4 contact; // own hull, target hull, bearing, distance
    vec4 craft; // autonomous shuttle origin and yaw
    vec4 touchdown; // fixed ground origin of the latest boost landing
    vec4 footDust[3]; // contact XZ, elapsed seconds, force
    vec4 room; // world-space seat centre, inside-only display power
    vec4 aisle; // walking distance, running clock, boarding flag
    mat4 portal; // 07 aperture in the same space as the armour shader
    vec4 optics; // head sensor blend, rear closure, seconds since ignition, cloud deck blend
    vec4 mouth; // entry centre xyz and seconds since alignment (-1 for manual)
    vec4 channel; // aperture scale, tunnel length, charge, normalised pilot thrust
    vec4 halfBaseline; // world-space vector from head centre to right eye
    // Columns of the flight-to-planet rotation. W stores radius (m),
    // remaining arc length (m) and curvature of the local landing patch.
    vec4 planetX,planetY,planetZ;
} scene;
layout(set=0,binding=1) uniform sampler2D atlas;
layout(set=0,binding=2) uniform sampler2D telemetry;
layout(push_constant) uniform Instance { vec4 offset; } inst;
#ifdef FRAGMENT
layout(constant_id=0) const bool gammaTarget=false;
vec4 display(vec3 srgb, float a) {
    vec3 c=clamp(srgb,0.,1.);
    return vec4(gammaTarget ? c : c*c, a);
}
#endif
