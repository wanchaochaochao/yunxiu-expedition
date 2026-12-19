// Included in expedition. One clock for the two eyes, the ride and the captions.
// Bearings turn the rider's horizontal reference only. Pitch and roll remain tracked.
namespace tour {
enum Site {
#define SIGHT(id, name, x, y, z) id,
#include "sights.inc"
#undef SIGHT
    Count
};
constexpr Point3 landmarks[]={
#define SIGHT(id, name, x, y, z) {x,y,z},
#include "sights.inc"
#undef SIGHT
};
// The route is a uniform cubic B-spline. A sight is a timing marker ONLY.
// No point of interest can rotate the rider, headset or weapon.
struct Key { Point3 p; Site view=Count; };
#include "route.inc"
struct Frame { Point3 eye; float yaw,pitch; };
struct Course {
    static constexpr int n=int(std::size(shots)),steps=64,last=(n-1)*steps;
    // The first arc turns 180 degrees within the shrine. Clear the altar
    // slowly, accelerate once, then hold the same 3D ground speed to arrival.
    static constexpr float cruise=12.f, exitSpeed=.66f;
    static constexpr float lift=1.2f, launch=10.f, land=9.f;
    float at[n]{},meters[last+1]{};
    float exitAt=0,cruiseAt=0,brakeAt=0,cruiseFrom=0;
    float seconds=0,total=0,visit[Count]{};
    static Point3 control(int i){
        if(i<0)return shots[0].p*2-shots[1].p;
        if(i>=n)return shots[n-1].p*2-shots[n-2].p;
        return shots[i].p;
    }
    static Frame frame(int i,float u){
        const Point3 p=control(i-1),a=control(i),b=control(i+1),q=control(i+2);
        const float v=1-u;
        // Derivative in the same basis as position, evaluated analytically.
        // Only its horizontal projection steers. Never tilt the horizon.
        Point3 tangent=(a-p)*(v*v)+(b-a)*(1+2*u*v)+(q-b)*(u*u);
        Point3 eye=a+((p-a)*(v*v*v)+(b-a)*(1+3*u+3*u*u-3*u*u*u)+(q-a)*(u*u*u))*(1.f/6);
        return {eye,yawTo({},tangent),std::atan2(tangent.y,std::hypot(tangent.x,tangent.z))};
    }
    // Integral of smoothstep velocity. Both acceleration and speed match
    // the adjoining constant portions at the ends of each ramp.
    static float ramp(float t,float duration){
        float u=t/duration;
        return t*u*u*(1-.5f*u);
    }
    float distanceAt(float t)const{
        if(t<=0)return 0;
        if(t<lift)return exitSpeed*ramp(t,lift);
        if(t<exitAt)return exitSpeed*(t-.5f*lift);
        if(t<cruiseAt)return exitSpeed*(t-.5f*lift)+(cruise-exitSpeed)*ramp(t-exitAt,launch);
        if(t<brakeAt)return cruiseFrom+(t-cruiseAt)*cruise;
        if(t<seconds)return total-cruise*ramp(seconds-t,land);
        return total;
    }
    float timeAt(float metres)const{
        if(metres<=0)return 0;
        if(metres>=total)return seconds;
        if(metres>=cruiseFrom && metres<=total-.5f*land*cruise)
            return cruiseAt+(metres-cruiseFrom)/cruise;
        float lo=0,hi=seconds;
        for(int i=0;i<26;++i){
            float mid=(lo+hi)*.5f;
            if(distanceAt(mid)<metres)lo=mid;else hi=mid;
        }
        return (lo+hi)*.5f;
    }
    Course(){
        // Arc length is the only input to the clock. Neither curvature,
        // slope, labels nor frame rate can trigger a speed change.
        auto prev=frame(0,0).eye;
        double length=0;
        for(int j=1;j<=last;++j){
            int i=(j-1)/steps;
            auto next=frame(i,float(j-i*steps)/steps).eye;
            length+=norm(next-prev);
            meters[j]=float(length);
            prev=next;
        }
        total=meters[last];
        const float exitDistance=meters[6*steps]; // straight through the west gate
        exitAt=.5f*lift+exitDistance/exitSpeed;
        cruiseFrom=exitDistance+.5f*launch*(cruise+exitSpeed);
        cruiseAt=exitAt+launch;
        brakeAt=cruiseAt+(total-.5f*land*cruise-cruiseFrom)/cruise;
        seconds=brakeAt+land;
        for(int i=0;i<n;++i){
            at[i]=timeAt(meters[i*steps]);
            if(shots[i].view!=Count)visit[shots[i].view]=at[i];
        }
    }
    // Older tour checkpoints used elapsed seconds with per-bend speed
    // limits. Interpolate between the same two route knots, so a save
    // beyond the new lap duration can still resume near its old location.
    float legacyTime(float t)const{
        static constexpr float v44[]={
            0.0f,4.5f,8.2f,11.6f,14.9f,18.4f,21.7f,24.2f,26.1f,27.8f,30.4f,36.9f,
            43.7f,52.8f,61.3f,70.0f,79.1f,82.5f,84.7f,86.5f,88.2f,90.1f,92.4f,94.9f,
            97.3f,99.5f,101.6f,104.6f,108.1f,112.7f,117.1f,122.4f,129.5f,137.3f,142.5f,147.1f,
            151.6f,158.0f,163.1f,167.1f,172.3f,177.4f,181.6f,185.7f,188.6f,192.3f,198.0f,203.3f,
            207.1f,211.2f,215.5f,219.6f,223.2f,227.5f,232.3f,237.6f,242.8f,246.9f,250.3f,253.5f,
            256.8f,260.2f,265.7f,270.7f,274.8f,279.8f,284.1f,289.7f,295.0f,300.7f,306.6f,312.9f,
            318.1f,322.8f,328.1f,333.0f,338.5f,343.6f,348.1f,351.9f,356.5f,364.0f,371.1f,376.5f,
            382.0f,388.1f,392.8f,396.6f,399.8f,401.9f,403.4f,406.4f,408.9f,410.7f,412.6f,414.5f,
            415.7f,418.3f,422.3f,425.9f,429.6f,433.7f,436.9f,439.3f,442.2f,446.5f,450.1f,453.8f,
            456.9f,460.8f,464.2f,467.6f,471.1f,475.8f,480.5f,484.2f,488.6f,494.4f,502.1f,508.3f,
            513.9f,519.8f,525.0f,531.0f,537.7f,543.8f,549.3f,555.0f,560.6f,566.1f,571.0f,575.9f,
            580.7f,588.28f,
        };
        static_assert(std::size(v44)==n);
        if(t>=v44[n-1])return -1;
        int j=int(std::upper_bound(v44+1,v44+n,t)-v44);
        float u=(t-v44[j-1])/(v44[j]-v44[j-1]);
        return at[j-1]+u*(at[j]-at[j-1]);
    }
    Frame sample(float t,GameFrame& f)const{
        const float d=distanceAt(t);
        int k=int(std::upper_bound(meters+1,meters+last,d)-meters)-1;
        // Invert arc length on the spline, sharing a derivative at each knot.
        const float ds=meters[k+1]-meters[k],r=clamp((d-meters[k])/ds);
        const float a=k>0?2*ds/(meters[k+1]-meters[k-1]):1.f;
        const float b=k+1<last?2*ds/(meters[k+2]-meters[k]):1.f;
        const float w=r+r*(1-r)*((a-1)*(1-r)+(1-b)*r);
        f.distance=total-d;f.progress=d/total;
        // Only named landmarks compete for caption time, even inside
        // buildings where the spline has many closely spaced controls.
        float nearest=2.5f;
        f.objective=Count;
        for(int i=0;i<Count;++i){
            float dt=std::abs(t-visit[i]);
            if(dt<nearest){nearest=dt;f.objective=i;}
        }
        f.caption=ease((2.5f-nearest)/.65f);
        return frame(k/steps,(k%steps+w)/steps);
    }
};
inline const Course& course(){static const Course path;return path;}
}
