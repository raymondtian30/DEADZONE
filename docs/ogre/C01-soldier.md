# Soldier bind space and palette

The Blender exporter writes triangle-list positions and normals in model bind space (Blender X, −Y, Z, with Z up), with four byte indices and four normalized float weights per vertex. Extra rig joints contribute to their nearest retained ancestor. The 15 pivot triples in the MHSK v1 header describe the exported rig. The game animates around its own rounded, artist-adjusted pivots in soldiergpu::actor.

| Slots | MPFB names in slot order | Runtime parents |
|---|---|---|
| 0–2 | root, spine02, head | none, 0, 1 |
| 3–5 | upperarm01.L, lowerarm01.L, wrist.L | 1, 3, 4 |
| 6–8 | upperarm01.R, lowerarm01.R, wrist.R | 1, 6, 7 |
| 9–11 | upperleg01.L, lowerleg01.L, foot.L | 0, 9, 10 |
| 12–14 | upperleg01.R, lowerleg01.R, foot.R | 0, 12, 13 |

Each column-major palette entry already transforms a bind-space point into posed model space. For a joint at p, the source composes parent × T(p) × R × T(−p). The last translation supplies the inverse bind. Wrists inherit the forearm matrix directly. Applying another inverse bind or composing the parent again would move the joint twice. Use fifteen identity matrices for the true bind pose. The default SoldierPose bends the arms.

For each vertex, sum the four weighted transformed positions. Transform normals with the rotational parts and normalize. After skinning, the legacy actor transform at facing zero maps model (x,y,z) to game (y,x,z), scaled by requested height / 1.66 and translated to the actor's feet. W01 then maps game (X,Y,Z) to OGRE (X,Z,Y).

## Reference vertex

Vertex 4976 of the shipped body blends the left thigh and shin. In a full crouch with zero gait, rotate around the shin pivot by −0.55 radians, then around the thigh pivot by +0.28 radians for the shin contribution. The thigh contribution uses the thigh rotation alone. Lower both points by 0.10 along Z and weight them by the file's weights. The result in model space is (0.20253228, 0.14034160, 0.38096784). The headless reference test reads the vertex and evaluates it through the actual source palette.
