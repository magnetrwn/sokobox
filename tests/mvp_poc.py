#!/usr/bin/env python3
"""
Python PoC for the sokobox static-tile-cache raw-GL path.

Replicates raylib 6.2 rlgl.h matrix code EXACTLY (column-major m-notation,
m0..m15) and verifies:

  (1) The MVP formula:  mvp_raw = rlMatrixMultiply(T, mvp_dyn)
      where T is identity with T.m12 = camera.x, T.m13 = camera.y.
      This must map a lattice point (scrx - cx, scry - cy) back to the
      original screen pixel (scrx, scry).

  (2) The dynamic-path identity: mvp_dyn alone maps a screen pixel to
      itself (no camera).

  (3) Documents the two suspected bugs in the raw-GL draw path:
      BUG 1: after rlDrawRenderBatchActive(), the shader is unbound
             (glUseProgram(0)), and begin_raw_draw() never re-enables it,
             so glDrawArrays produces no output.
      BUG 2: rlSetUniformMatrix(6, mvp) passes the *index* 6
             (RL_SHADER_LOC_MATRIX_MVP) as if it were a GL uniform
             location; it should use rlGetShaderLocsDefault()[6].

Coordinate space: everything in TOP-LEFT screen pixels (what DrawTexturePro
and to_isometric use). SetupViewport calls rlOrtho(0, w, h, 0, 0, 1), i.e.
left=0 right=w bottom=h top=0 (flipped y). GL window-y is bottom-up, so we
convert back to top-left-y at the end.
"""

# raylib Matrix: column-major m-notation, m0..m15.
# Stored as a flat list of 16 floats, index = m-number.


def identity():
    m = [0.0] * 16
    m[0] = m[5] = m[10] = m[15] = 1.0
    return m


# Exact copy of rlgl.h rlOrtho body (non-1.1).
def ortho(left, right, bottom, top, znear, zfar):
    mat = [0.0] * 16
    rl = right - left
    tb = top - bottom
    fn = zfar - znear
    mat[0] = 2.0 / rl
    mat[5] = 2.0 / tb
    mat[10] = -2.0 / fn
    mat[12] = -((left + right) / rl)
    mat[13] = -((top + bottom) / tb)
    mat[14] = -((zfar + znear) / fn)
    mat[15] = 1.0
    return mat


# Exact copy of rlgl.h rlMatrixMultiply.
def mmul(left, right):
    L, R = left, right
    r = [0.0] * 16
    r[0]  = L[0]*R[0] + L[1]*R[4] + L[2]*R[8]  + L[3]*R[12]
    r[1]  = L[0]*R[1] + L[1]*R[5] + L[2]*R[9]  + L[3]*R[13]
    r[2]  = L[0]*R[2] + L[1]*R[6] + L[2]*R[10] + L[3]*R[14]
    r[3]  = L[0]*R[3] + L[1]*R[7] + L[2]*R[11] + L[3]*R[15]
    r[4]  = L[4]*R[0] + L[5]*R[4] + L[6]*R[8]  + L[7]*R[12]
    r[5]  = L[4]*R[1] + L[5]*R[5] + L[6]*R[9]  + L[7]*R[13]
    r[6]  = L[4]*R[2] + L[5]*R[6] + L[6]*R[10] + L[7]*R[14]
    r[7]  = L[4]*R[3] + L[5]*R[7] + L[6]*R[11] + L[7]*R[15]
    r[8]  = L[8]*R[0] + L[9]*R[4] + L[10]*R[8] + L[11]*R[12]
    r[9]  = L[8]*R[1] + L[9]*R[5] + L[10]*R[9] + L[11]*R[13]
    r[10] = L[8]*R[2] + L[9]*R[6] + L[10]*R[10] + L[11]*R[14]
    r[11] = L[8]*R[3] + L[9]*R[7] + L[10]*R[11] + L[11]*R[15]
    r[12] = L[12]*R[0] + L[13]*R[4] + L[14]*R[8] + L[15]*R[12]
    r[13] = L[12]*R[1] + L[13]*R[5] + L[14]*R[9] + L[15]*R[13]
    r[14] = L[12]*R[2] + L[13]*R[6] + L[14]*R[10] + L[15]*R[14]
    r[15] = L[12]*R[3] + L[13]*R[7] + L[14]*R[11] + L[15]*R[15]
    return r


def to_floatv(mat):
    # rlMatrixToFloatV: array uploaded to GL with transpose=false.
    # v[i] = mat[i] (m-notation order).
    return list(mat)


def topleft(v, x, y, W, H):
    # GL reads the uploaded array column-major: GL[r][c] = v[c*4+r].
    # Apply to a column vertex (x, y, 0, 1), then convert GL window-y
    # (bottom-up) back to top-left screen pixels.
    clipx = v[0]*x + v[4]*y + v[8]*0.0 + v[12]
    clipy = v[1]*x + v[5]*y + v[9]*0.0 + v[13]
    ox = (clipx + 1.0) * (W / 2.0)
    oy = H - (clipy + 1.0) * (H / 2.0)  # window y (bottom-up) -> top-left
    return ox, oy


def main():
    W, H = 800.0, 600.0
    fails = 0

    # --- Dynamic path: modelview = identity, projection as SetupViewport. ---
    mv = identity()
    proj = ortho(0, W, H, 0, 0, 1)  # left=0 right=W bottom=H top=0
    mvp_dyn = mmul(mv, proj)
    vd = to_floatv(mvp_dyn)

    print("Dynamic path self-check (top-left pixel in -> same out):")
    dfail = 0
    for sx in range(0, 801, 40):
        for sy in range(0, 601, 37):
            gx, gy = topleft(vd, sx, sy, W, H)
            if abs(gx - sx) > 0.01 or abs(gy - sy) > 0.01:
                if dfail < 3:
                    print(f"  dyn identity ({sx},{sy}) -> ({gx:.4f},{gy:.4f}) FAIL")
                dfail += 1
                fails += 1
    print(f"  dynamic identity failures: {dfail}\n")

    # --- Camera translation in raylib MATH convention (tx->m12, ty->m13). ---
    cx, cy = 123.0, -45.0
    Tm = identity()
    Tm[12] = cx
    Tm[13] = cy
    Tm[14] = 0.0

    mvp_A = mmul(Tm, mvp_dyn)  # candidate A: T * mvp (the formula in use)
    vA = to_floatv(mvp_A)
    mvp_B = mmul(mvp_dyn, Tm)  # candidate B: mvp * T (wrong order)
    vB = to_floatv(mvp_B)

    # Pick a screen pixel, compute its lattice, check the raw path reproduces it.
    scrx, scry = 321.0, 456.0
    latx, laty = scrx - cx, scry - cy
    ax, ay = topleft(vA, latx, laty, W, H)
    bx, by = topleft(vB, latx, laty, W, H)
    print(f"Raw path: lattice({latx:.1f},{laty:.1f}) must map back to screen({scrx:.0f},{scry:.0f})")
    okA = abs(ax - scrx) < 0.01 and abs(ay - scry) < 0.01
    okB = abs(bx - scrx) < 0.01 and abs(by - scry) < 0.01
    print(f"  A: mvp = T * mvp_dyn   got({ax:.4f},{ay:.4f}) exp({scrx},{scry}) "
          f"{'OK' if okA else 'FAIL'}")
    if not okA:
        fails += 1
    print(f"  B: mvp = mvp_dyn * T   got({bx:.3f},{by:.3f}) exp({scrx},{scry}) "
          f"[expected to FAIL unless okB]")
    if okB and not okA:
        print("  NOTE: B works but A doesn't -> the MVP order is wrong!")

    # --- Robust sweep: candidate A across many cameras x pixels. ---
    print("\nRobust sweep (candidate A across 25 cameras x 25 pixels):")
    sweep_fail = 0
    for ci in range(25):
        for pi in range(25):
            cxi = -400 + ci * 35.0
            cyi = -300 + pi * 25.0
            T2 = identity()
            T2[12] = cxi
            T2[13] = cyi
            T2[14] = 0.0
            mr = mmul(T2, mvp_dyn)
            vr = to_floatv(mr)
            # a screen pixel inside the viewport
            psx = 200.0 + (pi % 5) * 50.0
            psy = 100.0 + (ci % 5) * 40.0
            plx, ply = psx - cxi, psy - cyi
            gx, gy = topleft(vr, plx, ply, W, H)
            if abs(gx - psx) > 0.01 or abs(gy - psy) > 0.01:
                sweep_fail += 1
    print(f"  sweep failures: {sweep_fail}")
    if sweep_fail:
        fails += sweep_fail

    # --- The two suspected bugs (documented, not numerically testable). ---
    print("\n=== DIAGNOSIS: Why static tiles don't render ===")
    print()
    print("After rlDrawRenderBatchActive() (called in begin_raw_draw):")
    print("  rlDrawRenderBatch() does:")
    print("    glUseProgram(shaderId)   # enable shader")
    print("    ... draw ...")
    print("    glBindVertexArray(0)     # UNBIND VAO")
    print("    glUseProgram(0)          # UNBIND SHADER  <-- KEY")
    print("    glBindTexture(2D, 0)     # unbind texture")
    print()
    print("Then begin_raw_draw() continues:")
    print("  rlEnableTexture(tex_id_)    # bind texture   OK")
    print("  rlSetUniformMatrix(6, mvp)  # set uniform    BUG: shader not active!")
    print("  rlEnableVertexArray(vao_)   # bind VAO       OK")
    print("  rlDrawVertexArray(off,cnt)  # draw           BUG: no active shader!")
    print()
    print("FIX 1: Add rlEnableShader(rlGetShaderIdDefault()) before setting uniforms")
    print("FIX 2: Use rlGetShaderLocsDefault()[6] instead of literal 6 for MVP loc")

    print()
    print(f"{'ALL CHECKS PASSED' if fails == 0 else f'{fails} CHECKS FAILED'}")
    return 0 if fails == 0 else 1


if __name__ == "__main__":
    raise SystemExit(main())
