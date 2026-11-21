// W04: legacy albedo = texture * vertex colour (the game's colours are display values: linearised here), and a
// glowing vertex adds albedo * glow * 1.7 (w3d::Renderer's main program).
@piece( custom_ps_functions )
@property( hlms_colour && hlms_uv_count1 && !hlms_shadowcaster )
    float dzHash(float2 q) {
        q -= floor(q / 289.0) * 289.0;
        return fract(sin(dot(q, float2(127.1, 311.7))) * 43758.5453);
    }
    float dzNoise(float2 q) {
        float2 i = floor(q), f = fract(q);
        f = f * f * (3.0 - 2.0 * f);
        return mix(mix(dzHash(i), dzHash(i + float2(1, 0)), f.x),
                   mix(dzHash(i + float2(0, 1)), dzHash(i + 1), f.x), f.y);
    }
@end
@end

@piece( custom_ps_posSampleNormal )
@property( hlms_colour && !hlms_shadowcaster )
    @property( hlms_uv_count1 )
    if (inPs.dzPositionDetile.w >= 0.0) {
        float3 pos = inPs.dzPositionDetile.xyz;
        float macroNoise = dzNoise((pos.xy + pos.z * float2(0.7, -0.4)) * 0.0045);
        @property( diffuse_map )
        if (inPs.dzPositionDetile.w > 0.0) {
            midf3 larger = SampleDiffuse(textureMaps@value(diffuse_map_idx), samplerState@value(diffuse_map_sampler),
                                         inPs.uv0.xy * 0.41 + float2(0.37, 0.61), texIndex_diffuseIdx).xyz;
            pixelData.diffuse.xyz = mix(pixelData.diffuse.xyz, larger * midf3_c(material.kD.xyz),
                                       midf_c(0.45 * smoothstep(0.3, 0.8, macroNoise) * inPs.dzPositionDetile.w));
        }
        @end
        float variation = 0.88 + 0.24 * dzNoise((pos.xy - pos.z * float2(1.0, 0.6)) * 0.0021);
        pixelData.diffuse.xyz *= midf_c(pow(variation, 2.2));
        @property( detail_map0 )
        if (inPs.dzUp > 0.7 && pos.z < 1.0) {
            midf3 gravel = detailCol0.xyz * midf3_c(material.kD.xyz * pow(float3(0.64, 0.62, 0.58), float3(2.2)));
            pixelData.diffuse.xyz = mix(pixelData.diffuse.xyz, gravel,
                                        midf_c(0.58 * smoothstep(0.36, 0.64, macroNoise)));
        }
        @end
    }
    @end
    float3 tint = float3(inPs.dzColour.xyz);
    @property( alpha_test_shadow_caster_only )
        float coverage = mix(0.45, 0.18, smoothstep(250.0, 1400.0, length(inPs.pos)));
        if (pixelData.diffuse.w < coverage) discard_fragment();
        if (dot(float3(pixelData.normal), -inPs.pos) < 0.0) pixelData.normal = -pixelData.normal;
        // Scanned cutouts keep their own colour. Generated cards use the legacy leaf tint.
        if (inPs.dzPositionDetile.w >= 0.0) tint = 0.28 + 1.25 * tint;
    @end
    pixelData.diffuse.xyz *= midf3_c(pow(tint, float3(2.2)));
@end
@end

@piece( custom_ps_preLights )
@property( hlms_colour && !hlms_shadowcaster )
	finalColour += pixelData.diffuse.xyz * inPs.dzGlow * midf_c( 1.7 );
@end
@end
