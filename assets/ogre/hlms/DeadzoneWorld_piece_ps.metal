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
    // F02a: legacy's sky (World3D.cpp kSkyFs; platform/ogre/WorldSky.h), along a world ray in OGRE axes.
    float dzSkyHash(float2 p) { return fract(sin(dot(p, float2(127.1, 311.7))) * 43758.5453); }
    float dzSkyNoise(float2 p) {
        float2 i = floor(p), f = fract(p);
        f = f * f * (3.0 - 2.0 * f);
        return mix(mix(dzSkyHash(i), dzSkyHash(i + float2(1, 0)), f.x),
                   mix(dzSkyHash(i + float2(0, 1)), dzSkyHash(i + float2(1, 1)), f.x), f.y);
    }
    float dzSkyFbm(float2 p) {
        float s = 0.0, a = 0.5;
        for (int i = 0; i < 5; i++) { s += a * dzSkyNoise(p); p *= 2.03; a *= 0.5; }
        return s;
    }
    @property( dz_grids )
    // F02c: legacy's falling rain (World3D.cpp rainSheets): four sheets of streaks at 90, 180, 360 and 720 units, fixed
    // in the world, none below the ground or inside a building (the zone grid's indoor flag, this floor, under 175).
    // `eye` and `dir` are game space; `zones` false for the sky (legacy's sky has no zones).
    float dzRainSheets(float3 eye, float3 dir, float dist, float t, bool zones, texture2d<float> dzZones,
                       constant PassBuffer &passBuf) {
        float acc = 0.0;
        const float2 side = length(dir.xy) > 0.001 ? normalize(float2(-dir.y, dir.x)) : float2(1.0, 0.0);
        const int2 zsize = int2(dzZones.get_width(), dzZones.get_height() / 2);
        for (int k = 0; k < 4; k++) {
            const float d = 90.0 * pow(2.0, float(k));
            if (d > dist) break;
            const float3 q = eye + dir * d;
            if (q.z < 0.0) continue;
            if (zones && q.z < 175.0) {
                const float2 zu = float2(q.x / passBuf.dzGrid0.z, clamp(q.y / passBuf.dzGrid0.w, 0.0, 0.9999));
                const int2 cell = clamp(int2(zu * float2(zsize)), int2(0), zsize - 1);
                if (dzZones.read(uint2(cell)).r > 0.5) continue;
            }
            const float fk = float(k);
            const float s = dot(q.xy, side) / 5.0 + q.z * 0.012;
            const float column = floor(s);
            const float h = fract(sin(column * 12.9898 + fk * 78.233) * 43758.5453);
            const float x = abs(fract(s) - 0.5 - (h - 0.5) * 0.6);
            const float speed = 330.0 * (0.85 + 0.3 * h);
            const float v = (q.z + t * speed) / (48.0 + 20.0 * h) + h * 13.0;
            const float cell = floor(v);
            const float h2 = fract(sin(cell * 3.17 + column * 1.31 + fk * 4.1) * 1753.3);
            const float f = fract(v);
            const float streak = step(0.55, h2) * smoothstep(0.0, 0.25, f) * (1.0 - smoothstep(0.55, 0.85, f));
            const float width = 0.05 + 0.06 / (1.0 + fk);
            const float px = fwidth(s);
            const float w = max(width, px * 0.8);
            acc += streak * (1.0 - smoothstep(w * 0.4, w, x)) * (width / w) * (0.5 / (1.0 + 0.6 * fk));
        }
        return acc;
    }
    float3 dzSky(float3 ray, constant PassBuffer &passBuf) {
        const float3 d = float3(ray.x, ray.z, ray.y);   // game axes
        float3 col = mix(passBuf.dzSkyHorizon.rgb, passBuf.dzSkyTop.rgb, sqrt(clamp(d.z, 0.0, 1.0)));
        if (d.z < 0.0) col = mix(passBuf.dzSkyHorizon.rgb, passBuf.dzFog.rgb, clamp(-d.z * 6.0, 0.0, 1.0));
        const float s = max(dot(ray, passBuf.dzSun.xyz), 0.0);
        col += passBuf.dzSunCol.rgb * passBuf.dzSkyHorizon.w *
               (smoothstep(0.9993, 0.9997, s) * 3.0 + pow(s, 64.0) * 0.35 + pow(s, 8.0) * 0.08);
        if (passBuf.dzSkyTop.w > 0.0 && d.z > 0.0) {
            const float h = dzSkyHash(floor(float2(atan2(d.y, d.x) * 380.0, d.z * 380.0)));
            if (h > 0.9965) col += float3(0.75 + 0.25 * fract(h * 91.0)) * passBuf.dzSkyTop.w * smoothstep(0.0, 0.08, d.z);
        }
        if (d.z > 0.01) {   // F02b: clouds
            const float2 p = d.xy / (d.z + 0.08) * 0.9 + float2(passBuf.dzSkyMisc.z * 0.006, passBuf.dzSkyMisc.z * 0.002);
            const float n = dzSkyFbm(p * 1.4);
            const float c = smoothstep(0.62 - passBuf.dzSkyMisc.x * 0.32, 0.92 - passBuf.dzSkyMisc.x * 0.2, n);
            const float3 lit = mix(passBuf.dzSkyHorizon.rgb * 1.05, float3(1.0), 0.55) * (0.55 + 0.45 * length(passBuf.dzSunCol.rgb));
            col = mix(col, lit * (0.85 + 0.25 * dzSkyFbm(p * 3.0 + 7.0)), c * smoothstep(0.01, 0.18, d.z) * 0.9);
        }
        return col;
    }
    @end
    @property( dz_grids )
    // W06: floor paint helpers (w3d::Renderer's isBlood, isPath).
    bool dzIsBlood(float4 c) { return c.a > 0.5 && c.r > 0.3 && c.g < 0.12 && c.b < 0.15; }
    bool dzIsPath(float4 c) {
        return abs(c.r - 110.0 / 255.0) < 0.002 && abs(c.g - 95.0 / 255.0) < 0.002 &&
               abs(c.b - 72.0 / 255.0) < 0.002 && abs(c.a - 85.0 / 255.0) < 0.002;
    }
    float4 dzTexel(texture2d<float> t, int2 at) {
        return t.read(uint2(clamp(at, int2(0), int2(t.get_width(), t.get_height()) - 1)));
    }
    float dzDisplayRed(float linearRed) {
        return linearRed <= 0.0031308 ? 12.92 * linearRed : 1.055 * pow(linearRed, 1.0 / 2.4) - 0.055;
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
    // PBS has already multiplied the sampled albedo by kD (white / pi for world materials).
    // Recover the texture channel before vertex tint and the grass/gravel base-colour mix.
    const float dzBaseRed = float(pixelData.diffuse.x) / material.kD.x;
    float dzVariation = 1.0;
    @property( diffuse_map )
    float dzLargerRed = dzBaseRed, dzDetileWeight = 0.0;
    @end
    if (inPs.dzPositionDetile.w >= 0.0) {
        float3 pos = inPs.dzPositionDetile.xyz;
        float macroNoise = dzNoise((pos.xy + pos.z * float2(0.7, -0.4)) * 0.0045);
        @property( diffuse_map )
        if (inPs.dzPositionDetile.w > 0.0) {
            midf3 larger = SampleDiffuse(textureMaps@value(diffuse_map_idx), samplerState@value(diffuse_map_sampler),
                                         inPs.uv0.xy * 0.41 + float2(0.37, 0.61), texIndex_diffuseIdx).xyz;
            dzLargerRed = float(larger.x);
            dzDetileWeight = 0.45 * smoothstep(0.3, 0.8, macroNoise) * inPs.dzPositionDetile.w;
            pixelData.diffuse.xyz = mix(pixelData.diffuse.xyz, larger * midf3_c(material.kD.xyz), midf_c(dzDetileWeight));
        }
        @end
        dzVariation = 0.88 + 0.24 * dzNoise((pos.xy - pos.z * float2(1.0, 0.6)) * 0.0021);
        pixelData.diffuse.xyz *= midf_c(pow(dzVariation, 2.2));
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
    @property( dz_grids && hlms_uv_count1 )
    {
        // W06: floor paint (road lines, carpets, stairs, paths, blood) over the ground, from the stacked paint grid:
        // this floor's half, or the other floor's half on its own ground (w3d::Renderer's main program).
        const float3 P = inPs.dzPositionDetile.xyz;
        const float3 N = normalize(inPs.dzNormal);
        const uint flags = uint(inPs.dzMat);
        const uint receiver = flags >> 7;
        const int layer = receiver == 2u ? 2 : int((flags >> 6) & 1u);
        const int layers = int(passBuf.dzGrid1.w);
        if (receiver != 0u && layer < layers && N.z > 0.5 && dot(float3(inPs.normal), -inPs.pos) > 0.0) {
            // Legacy modulates paint with display-space texture red. Metal decoded diffuse as sRGB.
            float dzTexR = dzDisplayRed(dzBaseRed);
            @property( diffuse_map )
            if (dzDetileWeight > 0.0)
                dzTexR = mix(dzTexR, dzDisplayRed(dzLargerRed), dzDetileWeight);
            @end
            dzTexR *= dzVariation;
            float3 alb = float3(pixelData.diffuse.xyz);
            const int2 tsz = int2(dzPaint.get_width(), dzPaint.get_height());
            const int planeH = tsz.y / layers;
            const int y0 = layer * planeH, y1 = y0 + planeH - 1;
            const float2 grid = saturate(P.xy / passBuf.dzGrid0.xy) * float2(tsz.x, planeH) + float2(0, y0);
            const int2 cell = clamp(int2(grid), int2(0,y0), int2(tsz.x-1,y1));
            float4 p = dzTexel(dzPaint, cell);
            if (dzIsPath(p)) {   // only the dirt trail needs a soft edge
                const float2 f = fract(P.xy / (passBuf.dzGrid0.x / float(tsz.x)));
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
            // The per-cell colours identify the classic renderer's detail patterns.
            // World XY keeps the tread, cracks and ironwork fixed to the receiving triangle.
            const uint4 ink = uint4(round(p * 255.0));
            const int2 xy = int2(floor(P.xy));
            if (all(ink == uint4(76,76,82,255))) { // 3 x 3 cell manhole and its dark seat
                float radius = length(fract(P.xy / 48.0) * 48.0 - 24.0);
                float check = (((xy.x >> 2) + (xy.y >> 2)) & 1) != 0 ? 6.0 : -6.0;
                float grey = (radius > 18.0 ? 92.0 : 58.0) + check;
                p.rgb = float3(grey, grey, grey+4.0)/255.0;
                if (radius >= 21.0) { p.rgb = float3(0.0); p.a = radius < 23.0 ? 0.45 : 0.0; }
            } else if (all(ink == uint4(36,36,40,255))) { // slotted drain
                int2 local = xy & 15;
                p.a = local.x >= 1 && local.x < 15 && local.y >= 3 && local.y < 13 ? 1.0 : 0.0;
                p.rgb = ((local.x & 3) < 2 ? float3(22,22,24) : float3(74,74,78))/255.0;
            } else if (all(ink == uint4(20,20,20,110))) { // cracked concrete
                if ((((xy.x*3 + xy.y*5) >> 1) & 7) >= 5) p.a = 0.0;
            } else if (all(ink == uint4(10,10,10,40))) { // tyre scuffs and scrapes
                if (((xy.x*2 + xy.y) & 7) < 3) { p.rgb = float3(0.85); p.a = 0.12; }
            }
            if (!dzIsBlood(p)) alb = mix(alb, material.kD.xyz * dzLinear(p.rgb * (0.82 + 0.18 * dzTexR)), p.a);
            // Blood: soft, ragged pools from the four nearest cells, only this floor's half.
            const float2 tc = grid - 0.5;
            const int2 c0 = int2(floor(tc));
            const float2 fr = fract(tc);
            float bl = 0.0;
            float3 bc = float3(0.0);
            for (int j = 0; j < 2; ++j) {
                for (int i = 0; i < 2; ++i) {
                    int2 at = c0 + int2(i, j);
                    at = int2(clamp(at.x, 0, tsz.x - 1), clamp(at.y, y0, y1));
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
                alb = mix(alb, material.kD.xyz * dzLinear((bc / bl) * (0.9 + 0.1 * dzTexR)), m * 0.92);
            }
            pixelData.diffuse.xyz = midf3_c(alb);
        }
    }
    @end
@end
@end

@piece( custom_ps_preLights )
@property( hlms_colour && !hlms_shadowcaster )
    @property( dz_grids && hlms_uv_count1 )
    float3 dzN = normalize(inPs.dzNormal);
    float2 dzUV = saturate((inPs.dzPositionDetile.xy + dzN.xy * 8.0) / passBuf.dzGrid0.zw);
    int2 dzSize = int2(dzZones.get_width(), dzZones.get_height() / 2);
    int2 dzCell = min(int2(dzUV * float2(dzSize)), dzSize - 1);
    if ((uint(inPs.dzMat) & 64u) != 0u) dzCell.y += dzSize.y;
    float3 dzZone = dzTexel(dzZones, dzCell).rgb;
    float dzAO = 1.0;
    @property( !alpha_test_shadow_caster_only )
    if (abs(dzN.z) < 0.3) {
        float z = fract((inPs.dzPositionDetile.z + 682.0) / 170.5) * 170.5;
        float corner = mix(0.5, 1.0, smoothstep(0.0, 26.0, z));
        if (dzZone.r > 0.5) corner *= mix(0.62, 1.0, smoothstep(0.0, 22.0, 170.0 - z));
        dzAO = mix(1.0, corner, 0.55 + 0.45 * dzZone.r);
    }
    @end
    float3 dzLocal = 0.0;
    if (passBuf.dzRoomTorch.w > 0) {
        float dist = length(inPs.pos);
        float3 ray = inPs.pos / max(dist, 0.001);
        float beam = smoothstep(0.90, 0.975, -ray.z) * pow(saturate(1.0 - dist / 1200.0), 1.5);
        dzLocal = float3(1.0, 0.97, 0.9) * (1.5 * passBuf.dzRoomTorch.w * beam * max(dot(float3(pixelData.normal), -ray), 0.25));
    }
    @end
	finalColour += pixelData.diffuse.xyz * inPs.dzGlow * midf_c( 1.7 );
	@property( dz_grids && hlms_lights_directional && hlms_num_shadow_map_lights )
	// W09: legacy sh = mix(1, shadow, sunShadow): soft or no sun shadows in fog, rain and at night.
	fShadow = mix( midf_c( 1.0 ), fShadow, midf_c( passBuf.dzGrid1.z ) );
	@end
@end
@end

// W08. OGRE bins and transforms the point lights. Only scan this fragment's cluster.
@property( dz_grids && hlms_colour && hlms_uv_count1 && hlms_forwardplus && !hlms_shadowcaster )
@undefpiece( forward3dLighting )
@piece( forward3dLighting )
    @insertpiece( forward3dHeader )
    const uint dzCount = bufferFetch1(f3dGrid, int(sampleOffset));
    for (uint i = 0; i < dzCount; ++i) {
        uint idx = bufferFetch1(f3dGrid, int(sampleOffset + 3u + i));
        float3 delta = readOnlyFetch(f3dLightList, int(idx)).xyz - inPs.pos;
        float dist = length(delta);
        float4 attenuation = readOnlyFetch(f3dLightList, int(idx + 3u));
        float side = attenuation.y > 0.5 ? dzZone.r : 1.0 - dzZone.r;
        float falloff = saturate(1.0 - dist * attenuation.w) * side;
        float ndl = saturate(dot(float3(pixelData.normal), delta / max(dist, 0.001)));
        dzLocal += readOnlyFetch(f3dLightList, int(idx + 1u)).rgb * (falloff * falloff * (0.35 + 0.65 * ndl));
    }
    finalColour += pixelData.diffuse.xyz * midf3_c(3.14159 * dzLinear(dzLocal));
@end
@end

@property( dz_grids && hlms_colour && hlms_uv_count1 && ambient_hemisphere && !hlms_shadowcaster )
@undefpiece( DoAmbientLighting )
@piece( DoAmbientLighting )
    float3 dzUpper = mix(passBuf.ambientUpperHemi.xyz, dzLinear(passBuf.dzRoomTorch.rgb * dzZone.b), dzZone.r);
    float3 dzLower = mix(passBuf.ambientLowerHemi.xyz, dzLinear(0.24 * passBuf.dzRoomTorch.rgb * dzZone.b), dzZone.r);
    float scale = pow(dzZone.g * dzAO, 2.2);
    pixelData.envColourD += midf3_c(mix(dzLower, dzUpper, float(ambientWD)) * scale);
    // W13c: no ambient specular. Legacy's ambient is diffuse only (its specular is the sun's). PBS weights a
    // specular ambient by Fresnel, which nears 1 at grazing angles: across a large ceiling seen edge-on, the
    // ceiling photo's normal and roughness ridges lit it in bright stripes where legacy's stays dark.
@end
@end

@property( !hlms_shadowcaster )
@piece( custom_ps_posExecution )
    @property( hlms_colour && hlms_uv_count1 && hlms_alphablend )
    if (inPs.dzMat == 63.0) {
        outPs_colour0.xyz = midf3_c(pow(float3(inPs.dzColour.xyz), float3(2.2)));
        outPs_colour0.w = inPs.dzColour.w;
    }
    @end
    @property( !hlms_render_depth_only )
    bool dzSkyPixel = false;
    @property( hlms_colour && hlms_uv_count1 )
    if ((uint(inPs.dzMat) & 63u) == 62u) {
        // F02a: the sky box round the eye (WorldSky.h). Legacy's sky is a display colour, unfogged.
        const float3 skyRay = normalize(passBuf.dzViewX.xyz * inPs.pos.x + passBuf.dzViewY.xyz * inPs.pos.y +
                                        passBuf.dzViewZ.xyz * inPs.pos.z);
        float3 sky = dzSky(skyRay, passBuf);
        if (passBuf.dzSkyMisc.w > 0.0) {
            // F02c: against the sky the streaks show grey, a shade darker or lighter than what is behind them.
            const float rs = dzRainSheets(float3(passBuf.dzViewX.w, passBuf.dzViewY.w, passBuf.dzViewZ.w),
                                          float3(skyRay.x, skyRay.z, skyRay.y), 1e5, passBuf.dzSkyMisc.y, false,
                                          dzZones, passBuf) * passBuf.dzSkyMisc.w;
            sky = mix(sky, mix(passBuf.dzFog.rgb, float3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));
        }
        sky = max(sky, 0.0);
        outPs_colour0.xyz = midf3_c(select(pow((sky + 0.055) / 1.055, float3(2.4)), sky / 12.92, sky <= 0.04045));
        outPs_colour0.w = 1.0;
        dzSkyPixel = true;
    }
    @end
    // F01: legacy's height fog (World3D.cpp kMainFs; platform/ogre/WorldFog.h is the same in C++). Thicker near the
    // ground, brighter toward the sun, mixed in display space as legacy mixes. Effects stay unfogged, as legacy's.
    bool dzFogged = passBuf.dzSunCol.w > 0.5 && !dzSkyPixel;
    @property( hlms_colour && hlms_uv_count1 )
    dzFogged = dzFogged && (uint(inPs.dzMat) & 63u) != 63u;
    @end
    if (dzFogged) {
        const float3 ray = passBuf.dzViewX.xyz * inPs.pos.x + passBuf.dzViewY.xyz * inPs.pos.y +
                           passBuf.dzViewZ.xyz * inPs.pos.z;
        const float dist = length(ray);
        const float zE = max(passBuf.dzSun.w, -50.0), zP = max(passBuf.dzSun.w + ray.y, -50.0);
        const float dz = zP - zE;
        const float eyeDensity = exp(-zE / 260.0);
        const float heightK = abs(dz) > 1.0 ? 260.0 * (eyeDensity - exp(-zP / 260.0)) / dz : eyeDensity;
        const float fogA = min(passBuf.dzGrid1.y, dist * passBuf.dzFog.w * heightK / eyeDensity);
        const float toward = max(dot(ray / max(dist, 0.001), passBuf.dzSun.xyz), 0.0);
        const float3 fogC = passBuf.dzFog.rgb + passBuf.dzSunCol.rgb * (0.45 * pow(toward, 6.0));
        // Glass (transparent mode) is premultiplied: fog the colour behind the alpha, then multiply again.
        float dzCover = 1.0;
        @property( transparent_mode )
        dzCover = max(float(outPs_colour0.w), 0.001);
        @end
        const float3 lin = max(float3(outPs_colour0.xyz) / dzCover, 0.0);
        const float3 enc = select(1.055 * pow(lin, float3(1.0 / 2.4)) - 0.055, 12.92 * lin, lin <= 0.0031308);
        float3 res = mix(enc, fogC, fogA);
        @property( hlms_colour && hlms_uv_count1 )
        if (passBuf.dzSkyMisc.w > 0.0) {
            // F02c: rain falling between the eye and this surface, as against the sky (the level, not the soldiers:
            // legacy drew them over its world frame).
            const float rs = dzRainSheets(float3(passBuf.dzViewX.w, passBuf.dzViewY.w, passBuf.dzViewZ.w),
                                          float3(ray.x, ray.z, ray.y) / max(dist, 0.001), dist, passBuf.dzSkyMisc.y,
                                          true, dzZones, passBuf) * passBuf.dzSkyMisc.w;
            res = mix(res, mix(passBuf.dzFog.rgb, float3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));
        }
        @end
        outPs_colour0.xyz = midf3_c(dzCover * select(pow(max((res + 0.055) / 1.055, 0.0), float3(2.4)), res / 12.92,
                                                     res <= 0.04045));
    }
    @end
@end
@end
