// W04: the game's vertex colour and glow, from the vertex to the pixel shader (see DeadzoneWorld_piece_vs).
// W04c: game-space position and de-tiling weight. W06: game-space normal and the raw material (64 and up: the other
// floor drawn with this one), and the floor grids' sizes in the pass buffer.
@piece( custom_VStoPS )
@property( hlms_colour && !hlms_shadowcaster )
	INTERPOLANT( midf4 dzColour, @counter(texcoord) );
    @property( hlms_uv_count1 )
        INTERPOLANT( float4 dzPositionDetile, @counter(texcoord) );
        @property( detail_map0 )INTERPOLANT( float dzUp, @counter(texcoord) );@end
        INTERPOLANT( float3 dzNormal, @counter(texcoord) );
        FLAT_INTERPOLANT( float dzMat, @counter(texcoord) );
    @end
	INTERPOLANT( midf dzGlow, @counter(texcoord) );
@end
@end

@property( dz_grids )
@piece( custom_passBuffer )
	float4 dzGrid0;   // xy: world units the paint grid's half covers; zw: the zone grid's
	float4 dzGrid1; // storey height, fog cap, sun shadow strength, paint plane count
    float4 dzRoomTorch; // ambient RGB (display space), torch strength
    // F01 (platform/ogre/WorldFog.h): the height fog.
    float4 dzFog; // fog RGB (display), fraction per unit of distance
    float4 dzSun; // xyz: towards the sun (world); w: the eye's game height
    float4 dzSunCol; // sun RGB (display); w: 1 fog on, 0 off
    // The rendering camera's world axes (xyz): right, up, back. World ray = mul by these of the view-space position.
    // w: the eye's game x, y, z (F02c).
    float4 dzViewX;
    float4 dzViewY;
    float4 dzViewZ;
    // F02a (platform/ogre/WorldSky.h): the sky.
    float4 dzSkyTop; // rgb (display), stars on
    float4 dzSkyHorizon; // rgb (display), sun disc on
    float4 dzSkyMisc; // clouds, time, cloud time, rain sheet
    // F02d/e (platform/ogre/WorldWet.h): wet ground and lamp glow.
    float4 dzWet; // wet, rain, lamp count, fog glow
    float4 dzLampPos[32]; // game xyz, reach (negative: a room light)
    float4 dzLampCol[32]; // rgb
    float4 dzLook; // x: 1 sum legacy's light terms before linearising (F04a); yzw spare
@end
@end
