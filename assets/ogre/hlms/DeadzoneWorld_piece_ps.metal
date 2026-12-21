// W04: legacy albedo = texture * vertex colour (the game's colours are display values: linearised here), and a
// glowing vertex adds albedo * glow * 1.7 (w3d::Renderer's main program).
@piece( custom_ps_functions )
@property( !hlms_shadowcaster )
    // Exact sRGB, both ways (F01/F04): legacy mixes display values; the target is sRGB.
    float3 dzToDisplay(float3 lin) {
        lin = max(lin, float3(0.0));
        return mix(1.055 * pow(lin, float3(1.0 / 2.4)) - 0.055, 12.92 * lin, step(lin, float3(0.0031308)));
    }
    float3 dzToLinear(float3 c) {
        return mix(pow(max((c + 0.055) / 1.055, float3(0.0)), float3(2.4)), c / 12.92, step(c, float3(0.04045)));
    }
@end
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
    // F02d: legacy's wet ground (World3D.cpp kMainFs). In and out in display space, game axes. Raindrops landing on
    // standing water ring it: the tilt they give the surface.
    float2 dzRipples(float2 p, float t) {
        float2 acc = float2(0.0);
        const float2 base = floor(p);
        for (int j = -1; j <= 1; j++) {
            for (int i = -1; i <= 1; i++) {
                const float2 c = base + float2(float(i), float(j));
                const float h = dzHash(c);
                const float2 ctr = c + float2(dzHash(c + 17.0), dzHash(c + 31.0));
                const float ph = fract(t * (0.9 + 0.5 * h) + h * 7.0);
                const float2 d = p - ctr;
                const float r = length(d);
                const float rr = ph * 0.85;
                const float w = (1.0 - ph) * (1.0 - smoothstep(0.0, 0.14, abs(r - rr)));
                acc += (r > 0.001 ? d / r : float2(0.0)) * w * sin((r - rr) * 45.0);
            }
        }
        return acc;
    }
    float3 dzSkyAt(float3 d, constant PassBuffer &passBuf) {
        return mix(passBuf.dzSkyHorizon.rgb, passBuf.dzSkyTop.rgb, sqrt(clamp(d.z, 0.0, 1.0)));
    }
    float3 dzWetGround(float3 col, float3 P, float3 N, float3 Np, float3 eye, float sh, constant PassBuffer &passBuf) {
        const float vDist = length(P - eye);
        const float3 V = (eye - P) / max(vDist, 0.001);
        const float3 L = float3(passBuf.dzSun.x, passBuf.dzSun.z, passBuf.dzSun.y);
        const float low = dzNoise(P.xy * 0.0035) * 0.7 + dzNoise(P.xy * 0.017) * 0.3;
        const bool onGround = P.z < 2.0 && P.z > -0.1;   // (car roofs and crate tops get wet, not puddles)
        const float puddle = onGround ? smoothstep(0.52, 0.68, low) : 0.0;
        float3 Nw = normalize(mix(Np, N, 0.55 + 0.4 * puddle));
        const float rippleK = passBuf.dzWet.y * (1.0 - smoothstep(250.0, 700.0, vDist));
        if (rippleK > 0.0) {
            const float2 rp = dzRipples(P.xy * 0.06, passBuf.dzSkyMisc.y) * rippleK;
            Nw = normalize(Nw + float3(rp * (0.18 + 0.5 * puddle), 0.0));
        }
        const float3 r = reflect(-V, Nw);
        const float fres = 0.03 + 0.97 * pow(1.0 - max(dot(Nw, V), 0.0), 5.0);
        const float wetK = 0.6 + 0.4 * puddle;
        col *= 1.0 - 0.38 * wetK;
        float3 refl = dzSkyAt(r, passBuf) * (0.55 + 0.45 * puddle);
        const float sharp = mix(70.0, 900.0, puddle);
        const int lamps = int(passBuf.dzWet.z);
        for (int i = 0; i < lamps; i++) {
            const float4 lp = passBuf.dzLampPos[i];
            if (lp.w < 0.0) continue;   // room lights do not reach the street
            const float3 d = lp.xyz - P;
            const float dist = length(d);
            const float reach = lp.w * 3.0;
            if (dist > reach) continue;
            const float near = 1.0 - dist / reach;
            refl += passBuf.dzLampCol[i].rgb * pow(max(dot(r, d / max(dist, 0.001)), 0.0), sharp) * near * (3.0 + 6.0 * puddle);
        }
        refl += passBuf.dzSunCol.rgb * pow(max(dot(r, L), 0.0), sharp) * sh * 4.0 * passBuf.dzGrid1.z;   // no glint off a hidden sun
        return col + refl * fres * wetK * 1.5;
    }
    // Game axes. The sky has no occluder, while a surface terminates the ray at its depth.
    float3 dzLampHaze(float3 dirV, float dist, constant PassBuffer &passBuf) {
        const float3 dzEye = float3(passBuf.dzViewX.w, passBuf.dzViewY.w, passBuf.dzViewZ.w);
        float3 glow = float3(0.0);
        const int lamps = int(passBuf.dzWet.z);
        for (int i = 0; i < lamps; i++) {
            const float4 lamp = passBuf.dzLampPos[i];
            if (lamp.w <= 0.0) continue;
            const float3 lp = lamp.xyz - dzEye;
            const float t = dot(lp, dirV);
            const float reach = lamp.w;
            if (t < 0.0 || t > dist) continue;
            const float d = length(lp - dirV * t);
            if (d > reach * 0.9) continue;
            glow += passBuf.dzLampCol[i].rgb * exp(-d / (reach * 0.22)) * min(1.0, t / 60.0) *
                    smoothstep(0.0, reach * 0.2, dist - t);
        }
        return glow * passBuf.dzWet.w * 0.35;
    }
    float3 dzSky(float3 ray, constant PassBuffer &passBuf) {
        const float3 d = float3(ray.x, ray.z, ray.y);   // game axes
        float3 col = mix(passBuf.dzSkyHorizon.rgb, passBuf.dzSkyTop.rgb, sqrt(clamp(d.z, 0.0, 1.0)));
        if (d.z < 0.0) col = mix(passBuf.dzSkyHorizon.rgb, passBuf.dzFog.rgb, clamp(-d.z * 6.0, 0.0, 1.0));
        const float s = max(dot(ray, passBuf.dzSun.xyz), 0.0);
        col += passBuf.dzSunCol.rgb * passBuf.dzSkyHorizon.w *
               (smoothstep(0.999978, 0.999995, s) * 3.0 + pow(s, 64.0) * 0.35 + pow(s, 8.0) * 0.08);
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
        float haze = passBuf.dzSunCol.w * smoothstep(0.00026, 0.00055, passBuf.dzFog.w);
        float3 fogColour = passBuf.dzFog.rgb + passBuf.dzSunCol.rgb * (0.45 * pow(s, 6.0));
        return mix(col, fogColour, haze * (0.94 - 0.27 * clamp(d.z, 0.0, 1.0)));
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
        float coverage = mix(0.45, inPs.dzPositionDetile.w >= 0.0 ? 0.11 : 0.14, smoothstep(250.0, 1400.0, length(inPs.pos)));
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
            // Use the same soil colour across both sides of a paving edge. Paint remains on top.
            if (receiver == 1u && abs(P.z - round(P.z / 170.5) * 170.5) < 1.0) {
                const int2 zs = int2(dzZones.get_width(), dzZones.get_height() / 2);
                const float2 g = P.xy / passBuf.dzGrid0.zw * float2(zs);
                const int2 at = clamp(int2(g), int2(0), zs - 1) + int2(0, layer * zs.y);
                const float4 zone = dzTexel(dzZones, at);
                const uint edges = 255u - uint(zone.b * 255.0 + 0.5);
                if (zone.r < 0.5 && edges != 0u) {
                    const float2 f = fract(g);
                    float d = 1.0;
                    if ((edges & 1u) != 0u) d = min(d, f.x);
                    if ((edges & 2u) != 0u) d = min(d, 1.0 - f.x);
                    if ((edges & 4u) != 0u) d = min(d, f.y);
                    if ((edges & 8u) != 0u) d = min(d, 1.0 - f.y);
                    const float grit = dzNoise(P.xy * 0.34);
                    const float width = 0.06 + 0.17 * dzNoise(P.xy * 0.057) + 0.05 * grit;
                    alb = mix(alb, material.kD.xyz * float3(0.19, 0.15, 0.105) * (0.6 + 0.8 * grit),
                              0.9 * (1.0 - smoothstep(0.0, width, d)));
                }
            }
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
    // Interpolate only visibility. Clamp the footprint to this storey before reading the stacked texture.
    if (dzN.z > 0.7 && (uint(inPs.dzMat) >> 7) == 1u) {
        int2 szAO = dzSize;
        float2 gridAO = clamp(dzUV * float2(szAO) - 0.5, float2(0.0), float2(szAO - 1));
        int2 loAO = int2(floor(gridAO)), hiAO = min(loAO + 1, szAO - 1);
        float2 fAO = fract(gridAO);
        int baseAO = (uint(inPs.dzMat) & 64u) != 0u ? szAO.y : 0;
        loAO.y += baseAO;
        hiAO.y += baseAO;
        dzAO = mix(mix(dzTexel(dzZones, loAO).a, dzTexel(dzZones, int2(hiAO.x, loAO.y)).a, fAO.x),
                     mix(dzTexel(dzZones, int2(loAO.x, hiAO.y)).a, dzTexel(dzZones, hiAO).a, fAO.x), fAO.y);
    }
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
        float beam = smoothstep(0.8776, 0.9872, -ray.z) * pow(saturate(1.0 - dist / 1200.0), 1.5);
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
    for (uint i = 0u; i < dzCount; ++i) {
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
    if (inPs.dzMat == 63.0 || inPs.dzMat == 60.0) {
        // F04: an effect's colour is a display value written as it is: exact sRGB to linear, so the target's encode
        // gives it back (pow 2.2 was up to 9 levels dark in the shadows; docs/ogre/F04-colour.md).
        const float3 c = clamp(float3(inPs.dzColour.xyz), 0.0, 1.0);
        outPs_colour0.xyz = midf3_c(dzToLinear(c));
        outPs_colour0.w = inPs.dzColour.w;
    }
    if (inPs.dzMat == 61.0) {
        // F02f: a veil (mist, dust in a lamp's light), as legacy's veil pass: the colour comes lit from the game, the
        // vertex alpha is its cover, plain distance fog (no height term).
        float3 c = float3(inPs.dzColour.xyz) * (1.0 + float(inPs.dzGlow));
        if (passBuf.dzSunCol.w > 0.5) c = mix(c, passBuf.dzFog.rgb, min(passBuf.dzGrid1.y, length(inPs.pos) * passBuf.dzFog.w));
        c = clamp(c, 0.0, 1.0);
        outPs_colour0.xyz = midf3_c(dzToLinear(c));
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
        if (passBuf.dzSunCol.w > 0.5 && passBuf.dzWet.w > 0.0)
            sky += dzLampHaze(skyRay.xzy, 1e5, passBuf);
        sky = max(sky, 0.0);
        outPs_colour0.xyz = midf3_c(dzToLinear(sky));
        outPs_colour0.w = 1.0;
        dzSkyPixel = true;
    }
    @end
    @property( dz_grids && hlms_colour && hlms_uv_count1 && !hlms_alphablend && !alpha_test_shadow_caster_only )
    if (!dzSkyPixel && passBuf.dzLook.x > 0.5) {
        // F04a: legacy sums its light terms in display values and then multiplies the albedo; W07 linearised each
        // term on its own and PBS adds them, which is far darker wherever two overlap (sun and sky by day, a lamp
        // and the sky by night: 0.3 + 0.5 is 0.61 linear, not 0.07 + 0.22). Add back the difference on the albedo:
        // legacy's sum, linearised, less the terms PBS added. PBS's highlights stay as they are.
        const float3 n = normalize(float3(pixelData.normal));
        const float3 nw = passBuf.dzViewX.xyz * n.x + passBuf.dzViewY.xyz * n.y + passBuf.dzViewZ.xyz * n.z;
        const float ndl = max(dot(nw, passBuf.dzSun.xyz), 0.0);
        float sh = 1.0;
        @property( hlms_lights_directional && hlms_num_shadow_map_lights )
        sh = float(fShadow);
        @end
        const float3 ambOut = pow(max(passBuf.ambientUpperHemi.xyz, 0.0), float3(1.0 / 2.2));
        const float3 amb = mix(ambOut, passBuf.dzRoomTorch.rgb * dzZone.b, dzZone.r) * (0.62 + 0.38 * nw.y) * dzZone.g * dzAO;
        const float3 sun = passBuf.dzSunCol.rgb * ndl * sh;
        const float3 pbsSum = float3(pixelData.envColourD) + dzLinear(passBuf.dzSunCol.rgb) * ndl * sh + dzLinear(dzLocal);
        const float3 albLin = float3(pixelData.diffuse.xyz) / max(float3(material.kD.xyz), float3(1e-4));
        // V03j: legacy's colour is albedo x light in display values. Linearising the light with x^2.2 and letting the
        // target encode exact sRGB is darker near black (display 0.1 comes back as 0.073), which took a quarter off
        // walls lit only by the night sky (harbor night-storm luma 0.76). Form legacy's product in display values and
        // decode it exactly instead.
        const float3 legacyLin = dzToLinear(dzToDisplay(albLin) * max(amb + sun + dzLocal, 0.0));
        outPs_colour0.xyz = midf3_c(max(float3(outPs_colour0.xyz) + legacyLin - albLin * pbsSum, 0.0));
    }
    @end
    @property( hlms_colour && hlms_uv_count1 )
    if (!dzSkyPixel && ((uint(inPs.dzMat) & 63u) == 15u || (uint(inPs.dzMat) & 63u) == 17u)) {
        // F03: glass (15) and water (17) mirror the sky, as legacy's kMainFs: half the lit colour, mixed toward the sky
        // gradient along the reflected ray (dimmer indoors) by a Fresnel term. A pane's cover rises from 0.22 head on
        // toward a mirror at a glancing angle, and a lit window (glow) is nearly opaque. In display space, before the
        // fog. (PBS's own highlight stays in the lit colour; legacy adds 2 x its sun highlight.)
        const float3 n = normalize(float3(pixelData.normal));
        const float3 v = normalize(-inPs.pos);
        const float ndv = max(dot(n, v), 0.0);
        const float3 rv = reflect(-v, n);
        const float3 rw = passBuf.dzViewX.xyz * rv.x + passBuf.dzViewY.xyz * rv.y + passBuf.dzViewZ.xyz * rv.z;
        const float3 sky = dzSkyAt(float3(rw.x, rw.z, rw.y), passBuf) * (0.4 + 0.6 * (1.0 - dzZone.r));
        const float fres = 0.3 + 0.6 * pow(1.0 - ndv, 3.0);
        // Legacy adds a lit window's glow after this mix, at full strength: take the piece's own glow term (preLights)
        // out first.
        const float3 glowLin = float3(pixelData.diffuse.xyz) * float(inPs.dzGlow) * 1.7;
        const float3 lin = max(float3(outPs_colour0.xyz) - glowLin, 0.0);
        const float3 enc = dzToDisplay(lin);
        // Legacy: col += alb * glow * 1.7 in display values (alb: the albedo, here PBS's diffuse over kD).
        const float3 albLin = max(float3(pixelData.diffuse.xyz) / max(float3(material.kD.xyz), float3(1e-4)), 0.0);
        const float3 alb = dzToDisplay(albLin);
        const float3 res = max(mix(enc * 0.5, sky, fres) + alb * float(inPs.dzGlow) * 1.7, 0.0);
        outPs_colour0.xyz = midf3_c(dzToLinear(res));
        if ((uint(inPs.dzMat) & 63u) == 15u)
            outPs_colour0.w = midf_c(clamp(0.22 + 0.6 * pow(1.0 - ndv, 3.0) + float(inPs.dzGlow) * 0.5, 0.0, 0.92));
    }
    @end
    // F01: legacy's height fog (World3D.cpp kMainFs; platform/ogre/WorldFog.h is the same in C++). Thicker near the
    // ground, brighter toward the sun, mixed in display space as legacy mixes. Only physical puffs receive fog.
    bool dzParticle = false;
    bool dzFogged = passBuf.dzSunCol.w > 0.5 && !dzSkyPixel;
    @property( hlms_colour && hlms_uv_count1 )
    dzParticle = inPs.dzMat == 60.0;
    dzFogged = dzFogged && (uint(inPs.dzMat) & 63u) != 63u && (uint(inPs.dzMat) & 63u) != 61u;   // effects, veils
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
        // A Transparent-mode datablock would be premultiplied: fog the colour behind the alpha, then multiply again.
        // (Glass is Fade since F03, straight alpha: dzCover stays 1 for it.)
        float dzCover = 1.0;
        @property( transparent_mode )
        dzCover = max(float(outPs_colour0.w), 0.001);
        @end
        const float3 lin = max(float3(outPs_colour0.xyz) / dzCover, 0.0);
        float3 enc = dzToDisplay(lin);
        @property( hlms_colour && hlms_uv_count1 && !alpha_test_shadow_caster_only )
        if (!dzParticle && passBuf.dzWet.x > 0.5) {
            // F02d: wet ground out of doors, before the fog (legacy's order). Leaf cards stay dry.
            const float3 dzN = normalize(inPs.dzNormal);
            if (dzN.z > 0.7 && dzZone.r < 0.5) {
                const float3 nv = float3(pixelData.normal);
                const float3 nw = passBuf.dzViewX.xyz * nv.x + passBuf.dzViewY.xyz * nv.y + passBuf.dzViewZ.xyz * nv.z;
                float dzSh = 1.0;
                @property( hlms_lights_directional && hlms_num_shadow_map_lights )
                dzSh = float(fShadow);
                @end
                enc = dzWetGround(enc, inPs.dzPositionDetile.xyz, dzN, normalize(nw.xzy),
                                  float3(passBuf.dzViewX.w, passBuf.dzViewY.w, passBuf.dzViewZ.w), dzSh, passBuf);
            }
        }
        @end
        float3 res = mix(enc, fogC, fogA);
        @property( hlms_colour && hlms_uv_count1 )
        if (!dzParticle && passBuf.dzSkyMisc.w > 0.0) {
            // F02c: rain falling between the eye and this surface, as against the sky (the level, not the soldiers:
            // legacy drew them over its world frame).
            const float rs = dzRainSheets(float3(passBuf.dzViewX.w, passBuf.dzViewY.w, passBuf.dzViewZ.w),
                                          float3(ray.x, ray.z, ray.y) / max(dist, 0.001), dist, passBuf.dzSkyMisc.y,
                                          true, dzZones, passBuf) * passBuf.dzSkyMisc.w;
            res = mix(res, mix(passBuf.dzFog.rgb, float3(0.8), 0.3), clamp(rs * 0.45, 0.0, 0.6));
        }
        if (!dzParticle && passBuf.dzWet.w > 0.0)
            res += dzLampHaze(ray.xzy / max(dist, 0.001), dist, passBuf);
        @end
        outPs_colour0.xyz = midf3_c(dzCover * dzToLinear(res));
    }
    @end
@end
@end
