// W04: legacy albedo = texture * vertex colour (the game's colours are display values: linearised here), and a
// glowing vertex adds albedo * glow * 1.7 (w3d::Renderer's main program).
@piece( custom_ps_posSampleNormal )
@property( hlms_colour && !hlms_shadowcaster )
	pixelData.diffuse.xyz *= midf3_c( pow( float3( inPs.dzColour.xyz ), float3( 2.2 ) ) );
@end
@end

@piece( custom_ps_preLights )
@property( hlms_colour && !hlms_shadowcaster )
	finalColour += pixelData.diffuse.xyz * inPs.dzGlow * midf_c( 1.7 );
@end
@end
