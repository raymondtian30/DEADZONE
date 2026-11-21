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
	float4 dzGrid1; // x: storey; y: maximum fixture fog fraction; z: the sun's shadow strength (W09)
    float4 dzRoomTorch; // ambient RGB (display space), torch strength
    float4 dzFog; // fixture fog RGB and density
@end
@end
