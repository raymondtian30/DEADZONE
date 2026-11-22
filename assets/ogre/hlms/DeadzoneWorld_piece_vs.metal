// W04: OGRE-Next 3.0 PBS ignores vertex colours. The world's vertices carry the game's colour (VES_DIFFUSE) and
// (material, glow, texture layer, de-tiling weight) in uv1; pass them to the pixel shader. OGRE (x, y, z) is game
// (x, z, y) (W01).
@piece( custom_vs_attributes )
@property( hlms_colour )	float4 colour [[attribute(VES_DIFFUSE)]];@end
@end

@piece( custom_vs_posExecution )
@property( hlms_colour && !hlms_shadowcaster )
	outVs.dzColour = midf4_c( input.colour );
	@property( hlms_uv_count1 )
		outVs.dzPositionDetile = float4( worldPos.xzy, input.uv1.w );
        // PBS already applies the inverse-transpose instance transform to the view-space normal.
        // Undo the rigid camera rotation before looking up world-space paint, zones and wall AO.
        float3 dzWorldNormal = mul(float3(outVs.normal), transpose(toFloat3x3(passBuf.view)));
        outVs.dzNormal = dzWorldNormal.xzy;
        @property( detail_map0 )outVs.dzUp = dzWorldNormal.y;@end
		outVs.dzMat = input.uv1.x;           // material, adjacent-floor bit and paint receiver
		outVs.dzGlow = midf_c( input.uv1.y );
	@else
		outVs.dzGlow = midf_c( 0.0 );
	@end
@end
@end
