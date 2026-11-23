@piece( custom_ps_posExecution )
@property( !hlms_shadowcaster && !hlms_render_depth_only )
    // OGRE multiplies view coordinates as row vectors. Undo the view rotation.
    float3x3 viewBasis=float3x3(passBuf.view[0].xyz, passBuf.view[1].xyz, passBuf.view[2].xyz);
    float3 ray=viewBasis*inPs.pos.xyz;
    float eyeHeight=85.0;
    float d=length(ray);
    float zE=max(eyeHeight,-50.0f);
    float zP=max(eyeHeight+ray.y,-50.0f);
    float dz=zP-zE;
    float eyeDensity=exp(-zE/260.0f);
    float heightK=abs(dz)>1.0f ? 260.0f*(eyeDensity-exp(-zP/260.0f))/dz : eyeDensity;
    float fogA=min(0.9215686321258545,d*0.0005731523269787431*heightK/eyeDensity);
    float3 fogC=float3(0.6352941393852234,0.6705882549285889,0.7176470756530762)+float3(0.8977499008178711,0.8378999829292297,0.7523999810218811)*0.45f*pow(max(dot(ray/max(d,0.001f),normalize(float3(-0.38756150007247925,0.81341552734375,-0.43376410007476807))),0.0f),6.0f);
    // Legacy mixes display-space colours. Encode PBS colour before mixing,
    // then return linear light to the sRGB render target.
    float3 linear=max(float3(outPs_colour0.xyz),0.0f);
    float3 encoded=select(1.055f*pow(linear,float3(1.0f/2.4f))-0.055f,12.92f*linear,linear<=0.0031308f);
    float3 result=mix(encoded,fogC,fogA);
    outPs_colour0.xyz=select(pow(max((result+0.055f)/1.055f,0.0f),float3(2.4f)),result/12.92f,result<=0.04045f);
@end
@end
