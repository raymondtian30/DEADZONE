// W04: the game's vertex colour and glow, from the vertex to the pixel shader (see DeadzoneWorld_piece_vs).
@piece( custom_VStoPS )
@property( hlms_colour && !hlms_shadowcaster )
	INTERPOLANT( midf4 dzColour, @counter(texcoord) );
    @property( hlms_uv_count1 )
        INTERPOLANT( float4 dzPositionDetile, @counter(texcoord) );
        @property( detail_map0 )INTERPOLANT( float dzUp, @counter(texcoord) );@end
    @end
	INTERPOLANT( midf dzGlow, @counter(texcoord) );
@end
@end
