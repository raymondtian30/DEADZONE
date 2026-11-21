// W04: OGRE-Next 3.0 PBS ignores vertex colours. The world's vertices carry the game's colour (VES_DIFFUSE) and
// (material, glow, texture layer) in uv1; pass the colour and the glow to the pixel shader.
@piece( custom_vs_attributes )
@property( hlms_colour )	float4 colour [[attribute(VES_DIFFUSE)]];@end
@end

@piece( custom_vs_posExecution )
@property( hlms_colour && !hlms_shadowcaster )
	outVs.dzColour = midf4_c( input.colour );
	@property( hlms_uv_count1 )
		outVs.dzPositionDetile = float4( input.position.xzy, input.uv1.w );
        @property( detail_map0 )outVs.dzUp = input.normal.y;@end
		// Leaf cards (mat 20, or a model cutout: layer < -1.5) carry a texture coordinate in glow, not light.
		const bool dzLeafCard = int( input.uv1.x + 0.5 ) == 20 || input.uv1.z < -1.5;
		outVs.dzGlow = dzLeafCard ? midf_c( 0.0 ) : midf_c( input.uv1.y );
	@else
		outVs.dzGlow = midf_c( 0.0 );
	@end
@end
@end
