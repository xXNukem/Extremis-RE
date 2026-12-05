// SDL D3D12 exposes storage as raw SRVs. HLSL loads use byte offsets.
#if defined(__METAL_VERSION__) || defined(__spirv__)
#define READ_UI(i) ui[(i)]
#define READ_COORDS(i) coords[(i)]
#else
#define READ_UI(i) ui.Load(uint(i) * 4u)
#define READ_COORDS(i) asint(coords.Load4(uint(i) * 16u))
#endif
#ifdef __METAL_VERSION__
#include <metal_stdlib>
using namespace metal;
vertex float4 vs(uint id [[vertex_id]]) {
#else
float4 vs(uint id:SV_VertexID):SV_Position {
#endif
    return float4(id==1?3:-1,id==2?3:-1,0,1);
}
struct Frame {uint4 dims,tint,flags;};
#ifdef __METAL_VERSION__
fragment float4 fs(float4 pos [[position]],constant Frame& f [[buffer(0)]],device const uint* ui [[buffer(1)]],device const int4* coords [[buffer(2)]],texture2d<float> world [[texture(0)]]) {
#else
cbuffer Params:register(b0,space3) {Frame f;}
#ifdef __spirv__
[[vk::combinedImageSampler]]
#endif
Texture2D world:register(t0,space2);
#ifdef __spirv__
[[vk::combinedImageSampler]]
#endif
SamplerState pointSampler:register(s0,space2);
#ifdef __spirv__
StructuredBuffer<uint> ui:register(t1,space2);
#else
ByteAddressBuffer ui:register(t1,space2);
#endif
#ifdef __spirv__
StructuredBuffer<int4> coords:register(t2,space2);
#else
ByteAddressBuffer coords:register(t2,space2);
#endif
float4 fs(float4 pos:SV_Position):SV_Target {
#endif
    int2 p=int2(pos.xy);
    uint packed=0;
    uint w=f.dims.x,h=f.dims.y;
    int x=-1,y=0;
    uint2 worldPos=uint2(p.x,min(p.y,int(h)-1));
    uint base=w+f.dims.w;
    if(f.dims.z!=0) {
        int4 xs=READ_COORDS(p.x);
        y=f.flags.y!=0?p.y:READ_COORDS(w+p.y).x;
        if(f.flags.y!=0) {
            x=p.x;
            worldPos=uint2(READ_COORDS(base+x).x,READ_COORDS(base+min(y,149)).y);
        } else if(y>=150) x=xs.w;
        else {
            int n=y<10?y:149-y;
            int counts[10]={60,48,40,32,24,20,16,12,8,4};
            int corner=n>=0 && n<10?counts[n]:0;
            if(xs.y>=0 && xs.y<corner) x=xs.y;
            else if(xs.z>=320-corner) x=xs.z;
            else if(xs.x>=corner && xs.x<320-corner) x=xs.x;
        }
        if(y>=150 && (x<0 || x>=320)) packed=READ_UI(64000+2*(y-150)+uint(x>=320));
        else if(x>=0 && x<320) packed=READ_UI(y*320+x);
    }
#ifdef __METAL_VERSION__
#define SAMPLE(q) world.read(q)
#else
#define SAMPLE(q) world.SampleLevel(pointSampler,(float2(q)+0.5)/float2(w,h),0)
#endif
    float4 color=SAMPLE(worldPos);
    if(y<150 && packed!=0 && x>=0 && x<320) {
        uint2 center=uint2(READ_COORDS(base+x).x,READ_COORDS(base+y).y);
        uint3 c=uint3(round(SAMPLE(center).rgb*255));
        uint reference=(c.r<<24)|(c.g<<16)|(c.b<<8)|255u;
        if(packed==1u) {
            uint3 dac=(c*63u+127u)/255u;
            packed=READ_UI(64100+dac.r+dac.g+dac.b);
        }
        if(f.flags.y==0 && packed==reference) packed=0;
    }
    uint3 rgb=packed!=0 ? uint3(packed>>24,(packed>>16)&255u,(packed>>8)&255u):uint3(round(color.rgb*255));
    if(f.tint.w!=0 || f.flags.x!=0 || (f.flags.w!=0 && f.flags.z==0)) {
        uint3 dac=(rgb*63u+127u)/255u;
        if(f.flags.x!=0) dac=uint3(0,min(63u,dac.y*2u),0);
        uint scale=((100u-f.tint.w)*65536u)/100u;
        rgb=(((dac*scale>>16)+f.tint.xyz*f.tint.w/100u)*255u+31u)/63u;
    }
    if(f.flags.z!=0) rgb=rgb*(100u-f.flags.z)/100u;
    return float4(float3(rgb)/255.0,1);
}
