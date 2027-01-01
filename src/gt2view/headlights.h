#pragma once
#include "gt2view/visual_damage.h"

namespace gt2view {
struct LampFit {
    float offset=.61f, height=.55f, nose=1.85f;
    std::array<float,2> lean{}; // ours: how the lamp glass runs forward per metre outwards and upwards (lamp_finder.h)
    static float Forward(const std::array<float,2>& lean,float outwards,float upwards) { return lean[0]*outwards+lean[1]*upwards; }

    // Both mesh formats use metres with -Z at the nose. Fit once at upload time.
    static LampFit From(std::span<const SceneVertex> vertices) {
        float front=0, width=0, roof=0;
        for (const auto& v : vertices) {
            if (v.pos[1]<.12f || v.pos[1]>2.5f || std::abs(v.pos[0])>1.3f) continue;
            if (v.pos[2]<0) width=std::max(width,std::abs(v.pos[0]));
            front=std::max(front,-v.pos[2]);
            roof=std::max(roof,v.pos[1]);
        }
        if (front<1 || front>3.8f || width<.45f) return {};
        LampFit fit{std::clamp(width*.68f,.42f,.83f),std::clamp(roof*.42f,.4f,.8f),front};
        float best=100;
        for (const auto& v : vertices) {
            const float back=front+v.pos[2];
            if (back<0 || back>.48f || std::abs(v.pos[1]-fit.height)>.18f) continue;
            const float score=back+std::abs(std::abs(v.pos[0])-fit.offset)*2+std::abs(v.pos[1]-fit.height);
            if (score<best) { best=score; fit.nose=-v.pos[2]; }
        }
        fit.nose+=.008f;
        return fit;
    }
    // Check the displaced exterior uploaded to the renderer. Duplicate triangle
    // corners must not turn one displaced vertex into a crushed lamp housing.
    int Mask(std::span<const SceneVertex> original, std::span<const SceneVertex> deformed) const {
        constexpr float crush=.12f, span=.08f;
        float left[2]{1,1}, right[2]{-1,-1};
        int mask=3;
        for (size_t j=0;j<std::min(original.size(),deformed.size()) && mask;++j) {
            const auto* p=original[j].pos;
            const int side=p[0]>0;
            if (!(mask & (1<<side)) || std::abs(p[2]+nose)>.26f ||
                std::abs(p[1]-height)>.16f || std::abs(std::abs(p[0])-offset)>.23f) continue;
            const auto* q=deformed[j].pos;
            const float dx=q[0]-p[0], dy=q[1]-p[1], dz=q[2]-p[2];
            if (dx*dx+dy*dy+dz*dz<crush*crush) continue;
            left[side]=std::min(left[side],p[0]);
            right[side]=std::max(right[side],p[0]);
            if (right[side]-left[side]>=span) mask &= ~(1<<side);
        }
        return mask;
    }
};

// Where the tail lamps are, from the corners of their polygons: metres, +Z at the tail.
struct TailFit {
    float offset=0, height=0, back=0;
    int corners=0;
    void Add(const float* p) {
        if(std::abs(p[0])<.25f || p[2]<.8f) return; // a third brake light, a lamp on the nose
        offset+=std::abs(p[0]); height+=p[1]; back=corners++ ? std::max(back,p[2]) : p[2];
    }
    void Done() { if(corners) offset/=corners, height/=corners; }
};

// Project the nearest four cars into the light's frame. The shader tests each
// lamp-to-surface segment against their silhouettes, including across bends.
inline void AddLampBlocker(HeadlightFrame& frame,const float* m,const float* car) {
    auto axis=[&](int j) {
        float v=0;
        for(int i=0;i<3;++i) v+=(car[12+i]-m[12+i])*m[j+i];
        return v;
    };
    float z=-axis(8)-frame.lamps[2], x=axis(0);
    if(z<.25f || z>=62 || std::abs(x)>3+.55f*z) return;
    const float sideways=std::abs(car[8]*m[0]+car[9]*m[1]+car[10]*m[2]);
    std::array<float,4> b{x,axis(4),z,.85f+sideways*1.35f};
    for(auto& next : frame.blockers) {
        if(!next[2]) { next=b; return; }
        if(next[2]>b[2]) std::swap(next,b);
    }
}

// Cover the damaged lens with a faceted, dark reflector. Keep it attached
// to the dent when the underlying mesh also deforms.
inline std::vector<SceneVertex> BrokenLenses(const LampFit& fit,int mask,const gt2::VisualDamage* dents) {
    std::vector<SceneVertex> vertices;
    for (int i=0;i<2;++i) {
        if(mask&(1<<i)) continue;
        auto point=[&](int j,float brightness) {
            SceneVertex v{};
            const float a=(j%12)*6.2831853f/12;
            const float radius=j<0?0.f:(j%3==0?.83f:1.f);
            v.pos[0]=(i?fit.offset:-fit.offset)+.151f*radius*std::cos(a);
            v.pos[1]=fit.height+.068f*radius*std::sin(a);
            v.pos[2]=-fit.nose-.012f-LampFit::Forward(fit.lean,std::abs(v.pos[0])-fit.offset,v.pos[1]-fit.height);
            if(dents) dents->Displace(v.pos);
            std::fill_n(v.color,3,brightness);
            return v;
        };
        for (int j=0;j<12;++j) {
            vertices.push_back(point(-1,.012f));
            vertices.push_back(point(j,j%3==0?.28f:.06f));
            vertices.push_back(point(j+1,.035f));
        }
    }
    return vertices;
}

struct BeamDetail {
    int segments, layers, sections;
    constexpr int Vertices() const { return 2*segments*layers*sections*6; }
};
constexpr BeamDetail kBeamDetails[] = {{10,5,1}, {16,10,2}, {24,16,3}};
constexpr int kHaloSegments = 10;
constexpr int kHighBeams = 16; // in HeadlightFrame::lamps[3], over the mask and the bulb
constexpr uint32_t kHazardVertices = 4*2*3*kHaloSegments;
constexpr uint32_t kLampVertexBudget = 3*6*kHaloSegments + kHazardVertices + kBeamDetails[2].Vertices();

inline uint16_t TailColour(uint16_t dark, uint16_t lit) { // CLUT entries: between the lamp switched off and the brake light
    if (!(lit & 0x7FFF)) return lit;
    uint16_t c = lit & 0x8000;
    for (int k = 0; k < 15; k += 5) c |= uint16_t(std::max(dark >> k & 31, (lit >> k & 31) * 5 / 8) << k);
    return c;
}

// The red haze around the tail lamps, stronger under braking: 20 triangles like the headlamps' halo.
inline void AppendTailGlow(std::vector<SceneVertex>& out,const TailFit& fit,bool tail,bool braking) {
    if(!fit.corners || (!tail && !braking)) return;
    const float power=braking?.34f:.13f, radius=braking?.30f:.24f;
    for(int i=0;i<2;++i) {
        auto vertex=[&](int j,float r,float light) {
            const float a=(j%kHaloSegments)*6.2831853f/kHaloSegments;
            SceneVertex v{};
            v.pos[0]=(i?fit.offset:-fit.offset)+r*std::cos(a);
            v.pos[1]=fit.height+r*.72f*std::sin(a);
            v.pos[2]=fit.back+.012f;
            v.color[0]=light; v.color[1]=light*.06f; v.color[2]=light*.03f;
            return v;
        };
        for(int j=0;j<kHaloSegments;++j)
            for(int k : {-1,j,j+1}) out.push_back(k<0?vertex(0,0,power):vertex(k,radius,0));
    }
}

// Ours: the four indicators, at the outer edge of the lamps. `tail` without corners: a body whose tail lamps were not found.
inline void AppendHazards(std::vector<SceneVertex>& out,const LampFit& front,const TailFit& tail) {
    for(int i=0;i<4;++i) {
        const bool rear=i>1;
        if(rear && !tail.corners) return;
        const float x=(rear?tail.offset+.05f:front.offset+.1f)*(i&1?1:-1), y=rear?tail.height:front.height-.02f, z=rear?tail.back+.02f:-front.nose-.02f;
        for(const auto& [radius,power] : {std::pair{.085f,1.f},std::pair{.32f,.42f}})
            for(int j=0;j<kHaloSegments;++j) for(int k : {-1,j,j+1}) {
                const float a=(k%kHaloSegments)*6.2831853f/kHaloSegments, light=k<0?power:0;
                SceneVertex v{};
                v.pos[0]=x+(k<0?0:radius*std::cos(a)); v.pos[1]=y+(k<0?0:radius*.72f*std::sin(a)); v.pos[2]=rear?z:z-LampFit::Forward(front.lean,std::abs(v.pos[0])-front.offset,v.pos[1]-front.height);
                v.color[0]=light; v.color[1]=light*.46f; v.color[2]=light*.03f;
                out.push_back(v);
            }
    }
}

// Nested light cones accumulate more scattering towards their axis. Additive
// triangles test the same depth buffer as smoke and never write depth.
inline std::vector<SceneVertex> LampGeometry(const HeadlightFrame& frame,bool glow,bool volume,int quality=0,bool lens=false,std::array<float,2> lean={}) {
    std::vector<SceneVertex> out;
    const auto detail=kBeamDetails[std::clamp(quality,0,2)];
    int segments=kHaloSegments;
    out.reserve((glow?6*kHaloSegments:0)+(lens?6*kHaloSegments:0)+(volume?detail.Vertices():0));
    for(int i=0;i<2;++i) {
        if(!(int(frame.lamps[3]) & (1<<i))) continue;
        const float side=i?1.f:-1.f, x=side*frame.lamps[0];
        auto vertex=[&](int j,float r,float z,float power,float squash) {
            const float a=(j%segments)*6.2831853f/segments;
            SceneVertex v{};
            v.pos[0]=x+side*.064f*z+r*std::cos(a);
            v.pos[1]=frame.lamps[1]-.024f*z+r*squash*std::sin(a);
            v.pos[2]=-frame.lamps[2]-z;
            const int bulb=std::min((int(frame.lamps[3])>>2)&3,2); // halogen, yellow, xenon
            if(int(frame.lamps[3])&kHighBeams) power*=1.7f;
            v.color[0]=power*(bulb==2?.84f:1); v.color[1]=power*(bulb==1?.82f:.94f); v.color[2]=power*(bulb==1?.3f:bulb==2?1.08f:.8f);
            return v;
        };
        // The body supplies the bright lens. Keep the diffuse halo in the
        // same plane so oblique views never expose a separate white disc.
        segments=kHaloSegments;
        const size_t flat=out.size();
        if(glow) for(int j=0;j<segments;++j) {
            out.push_back(vertex(j,0,0,.18f,1));
            for (int k : {j,j+1}) out.push_back(vertex(k,.34f,0,0,.72f));
        }
        // `lens`: a body without a picture of the lit lamp (GT2's own, by day) gets the light of the bulb in it.
        if(lens) for(int j=0;j<segments;++j) {
            out.push_back(vertex(j,0,0,1.1f,1));
            for (int k : {j,j+1}) out.push_back(vertex(k,.15f,0,0,.6f));
        }
        // Along the glass, and as near in depth as the lamps the disc laid over the body (scene.vert), which would cover it.
        for(size_t k=flat;k<out.size();++k) {
            out[k].pos[2]-=LampFit::Forward(lean,std::abs(out[k].pos[0])-frame.lamps[0],out[k].pos[1]-frame.lamps[1]);
            out[k].flags|=3u<<kNearTierShift | kCarNear | kStockDecalNear;
        }
        if(!volume) continue;
        float length=24;
        for(const auto& blocker:frame.blockers) {
            if(blocker[2]<=0 || blocker[2]>=length) break;
            if(std::abs(blocker[0]-x-side*.064f*blocker[2])<blocker[3] &&
               std::abs(blocker[1])<.8f) length=std::max(.1f,blocker[2]-1.7f);
        }
        segments=detail.segments;
        // Normalize the shell weights so increasing detail does not amplify the light.
        const bool standard=detail.sections==1;
        for(int layer=1;layer<=detail.layers;++layer) {
            const float t=float(layer)/detail.layers;
            const float weight=standard ? .027f*(1.2f-t) : (.105f/detail.layers)*(1.f-t*t)*(1.45f-.8f*t);
            for(int section=0;section<detail.sections;++section) {
                auto ring=[&](int j,int step) {
                    const float u=float(step)/detail.sections;
                    const float z=length*u*u;
                    const float fade=standard ? 1-u : (1-u*u)/(1+.16f*z);
                    const float radius=standard ? .15f+.215f*z : .12f+.19f*z;
                    return vertex(j,radius*t,z,weight*fade,standard?.44f:.38f);
                };
                auto a=ring(0,section), c=ring(0,section+1);
                for(int j=1;j<=segments;++j) {
                    auto b=ring(j,section), d=ring(j,section+1);
                    out.insert(out.end(),{a,b,c,b,d,c});
                    a=b; c=d;
                }
            }
        }
    }
    return out;
}
} // namespace gt2view
