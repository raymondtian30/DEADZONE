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
    @property( dz_grids )
    // W06: floor paint helpers (w3d::Renderer's isBlood, isPath).
    bool dzIsBlood(float4 c) { return c.a > 0.5 && c.r > 0.3 && c.g < 0.12 && c.b < 0.15; }
    bool dzIsPath(float4 c) {
        return abs(c.r - 122.0 / 255.0) < 0.002 && abs(c.g - 98.0 / 255.0) < 0.002 &&
               abs(c.b - 70.0 / 255.0) < 0.002 && abs(c.a - 150.0 / 255.0) < 0.002;
    }
    float4 dzTexel(texture2d<float> t, int2 at) {
        return t.read(uint2(clamp(at, int2(0), int2(t.get_width(), t.get_height()) - 1)));
    }
    float3 dzLinear(float3 c) { return pow(c, float3(2.2)); }
    @end
@end
@end

@piece( custom_ps_uniformDeclaration )
@property( dz_grids && !hlms_shadowcaster )
	, texture2d<float> dzPaint [[texture(@value(dzPaint))]]
	, texture2d<float> dzZones [[texture(@value(dzZones))]]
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
    const float dzTexR = float(pixelData.diffuse.x);   // W06: the surface texture's own red, before the tint
    float3 tint = float3(inPs.dzColour.xyz);
    @property( alpha_test_shadow_caster_only )
        float coverage = mix(0.45, 0.18, smoothstep(250.0, 1400.0, length(inPs.pos)));
        if (pixelData.diffuse.w < coverage) discard_fragment();
        if (dot(float3(pixelData.normal), -inPs.pos) < 0.0) pixelData.normal = -pixelData.normal;
        // Scanned cutouts keep their own colour. Generated cards use the legacy leaf tint.
        if (inPs.dzPositionDetile.w >= 0.0) tint = 0.28 + 1.25 * tint;
    @end
    pixelData.diffuse.xyz *= midf3_c(pow(tint, float3(2.2)));
    @property( dz_grids && hlms_uv_count1 )
    {
        // W06: floor paint (road lines, carpets, stairs, paths, blood) over the ground, from the stacked paint grid:
        // this floor's half, or the other floor's half on its own ground (w3d::Renderer's main program).
        const float3 P = inPs.dzPositionDetile.xyz;
        const float3 N = normalize(inPs.dzNormal);
        const bool otherFloor = inPs.dzMat > 63.5;
        const float rowBase = otherFloor ? 0.5 : 0.0;
        const bool ground = N.z > 0.7 && P.z < 1.0;
        const bool otherGround = otherFloor && N.z > 0.7 && abs(abs(P.z) - passBuf.dzGrid1.x) < 1.0;
        if ((ground && P.z > -0.1 && !otherFloor) || otherGround) {
            float3 alb = float3(pixelData.diffuse.xyz);
            const int2 tsz = int2(dzPaint.get_width(), dzPaint.get_height());
            float2 pu = P.xy / passBuf.dzGrid0.xy;
            pu.y = clamp(pu.y, 0.0, 0.9999) * 0.5 + rowBase;
            const int2 cell = int2(pu * float2(tsz));
            float4 p = dzTexel(dzPaint, cell);
            if (dzIsPath(p)) {   // only the dirt trail needs a soft edge
                const float2 f = fract(P.xy / (passBuf.dzGrid0.x / float(tsz.x)));
                const int y0 = int(rowBase * float(tsz.y) + 0.5), y1 = y0 + tsz.y / 2 - 1;
                float edge = 1.0;
                if (f.x < 0.48 && !dzIsPath(dzTexel(dzPaint, int2(max(cell.x - 1, 0), cell.y))))
                    edge = min(edge, smoothstep(0.0, 0.48, f.x));
                if (f.x > 0.52 && !dzIsPath(dzTexel(dzPaint, int2(min(cell.x + 1, tsz.x - 1), cell.y))))
                    edge = min(edge, smoothstep(0.0, 0.48, 1.0 - f.x));
                if (f.y < 0.48 && !dzIsPath(dzTexel(dzPaint, int2(cell.x, max(cell.y - 1, y0)))))
                    edge = min(edge, smoothstep(0.0, 0.48, f.y));
                if (f.y > 0.52 && !dzIsPath(dzTexel(dzPaint, int2(cell.x, min(cell.y + 1, y1)))))
                    edge = min(edge, smoothstep(0.0, 0.48, 1.0 - f.y));
                p.a *= edge;
            }
            if (!dzIsBlood(p)) alb = mix(alb, dzLinear(p.rgb * (0.82 + 0.18 * dzTexR)), p.a);
            // Blood: soft, ragged pools from the four nearest cells, only this floor's half.
            const float2 tc = pu * float2(tsz) - 0.5;
            const int2 c0 = int2(floor(tc));
            const float2 fr = fract(tc);
            const int halfH = tsz.y / 2, by0 = int(rowBase * float(tsz.y) + 0.5);
            float bl = 0.0;
            float3 bc = float3(0.0);
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    int2 at = c0 + int2(i, j);
                    at = int2(clamp(at.x, 0, tsz.x - 1), clamp(at.y, by0, by0 + halfH - 1));
                    const float4 q = dzTexel(dzPaint, at);
                    const float w = (i == 1 ? fr.x : 1.0 - fr.x) * (j == 1 ? fr.y : 1.0 - fr.y);
                    if (dzIsBlood(q)) {
                        bl += w;
                        bc += q.rgb * w;
                    }
                }
            }
            if (bl > 0.0) {
                const float rough = dzNoise(P.xy * 0.07) * 0.55 + dzNoise(P.xy * 0.23) * 0.3 + dzNoise(P.xy * 0.61) * 0.15;
                const float m = smoothstep(0.32, 0.62, bl + (rough - 0.5) * 0.85);
                alb = mix(alb, dzLinear((bc / bl) * (0.9 + 0.1 * dzTexR)), m * 0.92);
            }
            pixelData.diffuse.xyz = midf3_c(alb);
        }
    }
    @end
@end
@end

@piece( custom_ps_preLights )
@property( hlms_colour && !hlms_shadowcaster )
	finalColour += pixelData.diffuse.xyz * inPs.dzGlow * midf_c( 1.7 );
@end
@end
