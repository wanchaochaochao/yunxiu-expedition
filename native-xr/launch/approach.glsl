// Both the detailed patch and the cloud centres follow the same great
// circle as the planet. X is cross-track, positive Z is back up the route.
// Above the patch the feed has already centred the approach (zero yaw).
vec3 surfacePosition(vec3 point){
    vec3 planar=inst.offset.xyz+point;
    float bend=scene.planetZ.w;
    if(bend<=0.)return planar;
    float R=scene.planetX.w;
    float radial=R+185.+point.y;
    vec2 angle=vec2(point.x,point.z-scene.planetY.w)/R;
    vec2 sc=sin(angle),cc=cos(angle);
    vec3 up=-scene.globe.xyz;
    vec3 back=vec3(0.,-up.z,up.y);
    vec3 curved=scene.mech.xyz+vec3(radial*sc.x,0.,0.)+
        up*(radial*cc.x*cc.y-(R+185.+scene.flight.x))+
        back*(radial*cc.x*sc.y);
    return mix(planar,curved,bend);
}
