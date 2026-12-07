static bool bodyLow(u8 *en, const float *root, float *hipOut, float *headOut, float *centre = nullptr, bool wounded = false) {   // 0.19.18 the enemy's body as a capsule when it is low (crawling, kneeling, down)
    if (centre) centre[0] = centre[1] = centre[2] = 0.0f;
    // 0.19.40 (owner: "I couldn't kill crawling enemies"): 0.19.18 read the enemy's skeleton with JIN's joint numbers (his head 123 / hips) - another
    // rig, other numbers, so the "head" was some other joint and a crawler kept the upright capsule its body lies outside of. Now from the enemy's
    // own skeleton, no joint numbers: its highest joint is under 110 cm above its root = low; the capsule runs between its two joints farthest apart
    // (head end / feet end) within 2.2 m of the root
    u8 *n = fp::modelOf(en); if (!n) return false;
    if (!n || !readable(n + 0x278, 0x10)) return false; const float *W = *(float *const *)(n + 0x278); const int cnt = *(const int *)(n + 0x280) - 1;
    if (!W || cnt < 20 || cnt > fp::JOINT_CAP || !readable(W, (size_t)(cnt + 1) * 64)) return false;
    const float s = g_cfg.unitsPerM * 0.01f; float top = -1e30f; int far1 = -1; float fd = -1.0f;
    // Only a verified wounded actor can tolerate a small number of raised
    // accessory joints. Exclude these from BOTH ends of the ground capsule.
    // Living actors retain the historical strict highest-joint test.
    int lowCount=0, raisedCount=0;
    for (int j = 0; j < cnt; j++) { const float *P = W + (size_t)(j + 1) * 16 + 12; const float dx = P[0] - root[0], dy = P[1] - root[1], dz = P[2] - root[2];
        if (!std::isfinite(dx + dy + dz) || dx * dx + dy * dy > 220.0f * 220.0f * s * s || dz < -60.0f * s || dz > 260.0f * s) continue;
        if(wounded){if(dz>=110.f*s){++raisedCount;continue;}++lowCount;}
        if (centre && dz >= 20.0f * s && dz <= 180.0f * s && dx * dx + dy * dy <= 120.0f * 120.0f * s * s) { centre[0] += dx; centre[1] += dy; centre[2] += 1.0f; }
        if (dz > top) top = dz; const float h = dx * dx + dy * dy; if (h > fd) { fd = h; far1 = j; } }
    if (centre && centre[2] >= 12.0f) { centre[0] /= centre[2]; centre[1] /= centre[2]; } else if (centre) centre[2] = 0.0f;
    if (wounded && (lowCount<12 || raisedCount*3>lowCount)) return false;
    if (far1 < 0 || !(top < 110.0f * s)) return false;
    const float *F1 = W + (size_t)(far1 + 1) * 16 + 12; int far2 = -1; float fd2 = -1.0f;
    for (int j = 0; j < cnt; j++) { const float *P = W + (size_t)(j + 1) * 16 + 12; const float dx = P[0] - root[0], dy = P[1] - root[1], dz = P[2] - root[2];
        if (!std::isfinite(dx + dy + dz) || dx * dx + dy * dy > 220.0f * 220.0f * s * s || dz < -60.0f * s || dz > 260.0f * s) continue;
        if(wounded && dz>=110.f*s)continue;
        const float ex = P[0] - F1[0], ey = P[1] - F1[1], ez = P[2] - F1[2], d = ex * ex + ey * ey + ez * ez; if (d > fd2) { fd2 = d; far2 = j; } }
    if (far2 < 0) return false; const float *F2 = W + (size_t)(far2 + 1) * 16 + 12;
    for (int c = 0; c < 3; c++) { hipOut[c] = F2[c]; headOut[c] = F1[c]; }
    { static u64 nLog = 0; if (nLog++ % 200 == 0) logf("katana: low enemy %p - its body as a capsule %.0f cm long, highest joint %.0f cm above its root (%d joints)", (void *)en, sqrtf(fd2) / s, top / s, cnt); }
    return true; }
