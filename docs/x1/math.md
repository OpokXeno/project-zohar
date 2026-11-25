# Math

The game logic of Episode I computes positions, cameras, collisions and animations in single precision floats, and its decisions depend on the exact bits of the results: which side of a floor edge the player stands on, which camera zone is active, whether a sort ends. The console's float units did not follow IEEE arithmetic in every respect. They rounded toward zero, had no infinity and no NaN, and saturated where IEEE overflows. A host that computed the same formulas with its default rules would put characters on the wrong side of an edge, pick another camera, or hang in a loop that the console left.

The module keeps the console's results in four ways. The game threads run in a float mode that rounds as the console did. The compile policy keeps every multiply and add a separate, rounded operation. A header writes the console's rules down as functions for the places where they differ from IEEE. And a vector library in plain C replaces the code of the console's vector unit operation for operation.

[← Back to Episode I](README.md)

## Source files

| File | Content |
| --- | --- |
| `src/main/xgl_2.c` | The system library's vector math: angles, block copies, vector, matrix and quaternion functions, the matrix stack, float to integer conversion, sine and cosine |
| `src/main/m_math.c` | The game math library (`x1_MMath*`): random values, angle differences, Hermite curves, lengths, distances, directions, projections with clipping |
| `src/main/matrix_print.c` | The matrix and quaternion library (`x1_MATRIX_*`, `x1_QUAT_*`) and a second current matrix (`x1_CurMatrix`) |
| `engine/include/engine/zgs_vec.h`, `engine/support/zgs_vec.c` | The vector library in plain C |
| `engine/include/engine/zgs_console_float.h` | The rules of the console's float units, as functions |
| `port/x1_random.c` | The random generators of the system library |
| `engine/support/zgs_compat.c` | The double precision helpers and the C library's `rand` |

## The console's float units

The console's main processor had a float unit beside it, and a vector unit: a coprocessor that worked on four floats at once (four lanes, x, y, z and w) and ran small programs of its own from an instruction memory. The game used the vector unit for most of its vector and matrix work, partly through instructions written into the C code and partly through one small program kept resident in the coprocessor for the whole run. Both units shared one set of float rules, which `engine/include/engine/zgs_console_float.h` writes down for a float word with sign s, exponent field e and fraction f:

| Rule | Content |
| --- | --- |
| R1 Reading | Every word is a number. e = 255 is no infinity and no NaN but (1 + f × 2^-23) × 2^128, so the largest magnitude, the word 0x7fffffff, is about twice the host's `FLT_MAX`. A denormal reads as zero of its sign |
| R2 Overflow | A result beyond the largest magnitude is that magnitude with its sign. A result below the smallest normal magnitude is zero of its sign |
| R3 Division by zero | x / 0 is the largest magnitude with the exclusive-or of the signs, also for 0 / 0 |
| R4 Square root | The square root takes the magnitude of its argument |
| R5 Conversion to an integer | Truncation toward zero. 2^31 or more gives 0x7fffffff, -2^31 or less gives 0x80000000, and e = 255 counts as such a value of its sign |
| R6 Comparison | Words compare as the numbers of R1, so every comparison has an answer and +0 equals -0 |
| R7 Rounding | Results are rounded toward zero |
| R8 Alignment | The adder keeps no guard bits: before a sum, the operand with the smaller exponent loses every bit below the last mantissa bit of the other, then the sum is rounded toward zero. Most sums agree with IEEE. A sum of terms that cancel can differ in its last bits and its sign |

The header records which rules are measured on game data, which are the units' documented behaviour, and which are inferred from the others. Two of them are shown by places in the game: R1 and R2 by the camera zone normals of a field map that the console reads by R1 and clamps by R2, and R8 by a field entrance where the player stands on the shared edge of two camera zone triangles and the console picks the zone's camera only if the adder keeps no guard bit.

## How the module keeps the rules

### The float mode of the game threads

Every cooperative thread of the base's runtime calls `zrt_float_mode_enter` when it starts ([threads, clock and float mode](../base/runtime.md)), so the four game threads run in the console's mode. On x86-64 it sets the control register for rounding toward zero, flushing tiny results to zero and reading tiny inputs as zero. On ARM64 it sets rounding toward zero and flush to zero. On other processors it sets rounding toward zero through `fesetround`. In this mode an ordinary host operation on ordinary values gives the console's bits, which covers R7 and the denormal half of R1 and R2 everywhere at once.

The mode belongs to the base and serves all three games, because they ran on the same console. `zrt_float_mode_suspend` returns to rounding to nearest without flushing and gives a token, and `zrt_float_mode_resume` restores the mode from it. The double precision helpers below use that pair.

### No fused multiply-add

A fused multiply-add computes `a * b + c` with one rounding instead of two. The console's float units rounded every product before adding it. Compilers fuse by default on ARM64 and on x86-64 when the instruction set has it, which would change the last bits of many results and make them differ between platforms.

The interface library `zohar_fp_strict` of the top `CMakeLists.txt` turns contraction off: `-ffp-contract=off` with Clang and GCC, `/clang:-ffp-contract=off` with Clang in its MSVC form, and `/fp:precise` with MSVC itself, which does not fuse under that mode. `zohar_x1_flags` in `games/CMakeLists.txt` links it, so every unit library and the port library are compiled without fused operations, and `zohar_x1_saves` links it too. In the base, the runtime, the script machine and the scene renderer's vertex stage compile their sources the same way, because the game state reads what they compute. `engine/include/engine/zgs_vec.h` repeats the rule inside the code with `#pragma STDC FP_CONTRACT OFF`, so that a file that includes it stays correct even if built under another policy.

### The rules as functions

The float mode cannot make the host read a word with an all-ones exponent as a number, or make a division by zero give the largest magnitude. Those cases need code. `engine/include/engine/zgs_console_float.h` provides it as inline functions:

- `zgs_console_add`, `zgs_console_sub`, `zgs_console_mul`, `zgs_console_div`, `zgs_console_sqrt`, `zgs_console_lt`, `zgs_console_le`, `zgs_console_eq` and `zgs_console_to_int` give the plain host result, bit for bit, when the operands are ordinary floats and the result is finite. Otherwise they compute by the rules.
- `zgs_console_add_aligned` and `zgs_console_sub_aligned` apply R8, and `zgs_console_orient` computes the side of a point against an edge with six products and five sums in the console's order, as the field's floor and camera zone tests do. It takes the slow path through the console's adder only when the exact sum lies near zero, where the order and the guard bits decide the sign.
- The console's largest magnitude does not fit a host float, so the float functions return `FLT_MAX` with the sign in its place. For sites that compute with such numbers, `zgs_console_value` reads a word as a double by R1, and the `zgs_console_wide_*` family computes on doubles in the console's range, rounding each step to single precision (`zgs_console_round`), with `zgs_console_narrow` back to a float.

The functions stand wherever an operation of the game logic could meet such a case: every division whose divisor is not shown to be other than zero, every square root of a value that can be negative, the inverse sine and cosine and `fmodf` (`zgs_console_asin`, `zgs_console_acos`, `zgs_console_fmod`), whose results outside their domain the console's library computed as 0 / 0 in the float unit. `zgs_console_library_sqrt` is the library's root, which gives the largest float for a negative argument, where the unit's root takes the magnitude. Since the threads round toward zero, an operation that overflows gives `FLT_MAX` by itself, so once these operations follow the rules every later value stays a number. A script over the compiler's syntax trees keeps the code that way ([automated checks](../guide/checks.md#the-float-checks)). Entry A5 of the defect register lists the places where the difference was seen (see [options and the defect register](options-and-defects.md)): zero divisors and zero lengths in enemy steps, splines, inverse kinematics, the camera, shadows, doors and the shooting game's balls, the alpha sort of the model library, and the script machine's float operations. On the host, the IEEE results there gave positions that were NaN and two hangs that the console does not have. R8 is applied in the field's floor and camera zone tests (`src/main/Undulate.c`, `src/main/game_camera.c`).

A conversion to `int` follows R5 through a compiler option (`zohar_console_casts` in the top `CMakeLists.txt`): the language leaves a value outside the type undefined and processors differ, and with the option the compiler saturates as the console's instruction did. The option would saturate an unsigned or a narrow type at that type's own ends, where the console converted to 32 bits and kept the low ones, so a conversion to such a type is written through `int`, or through `zgs_console_to_uint` for an unsigned one.

## The vector library

`engine/include/engine/zgs_vec.h` and `engine/support/zgs_vec.c` replace the vector unit's code with plain C that gives the same single precision results: the same operations in the same order, each product rounded before it is added. The library is ordinary scalar C. It does not try to use the host's vector instructions, because what matters is the order of the roundings, not the speed of four lanes.

Its conventions follow the unit:

- A vector is the game's `Vector4` (x, y, z, w). Functions named `_xyz` compute lanes x, y and z and copy lane w from their first operand, as the unit's code did when it wrote only three lanes of a register loaded from that operand.
- A matrix is the game's `Matrix4`, four rows of four floats. A matrix m applied to v is m[0] × v.x + m[1] × v.y + m[2] × v.z + m[3] × v.w, summed lane by lane in that order. Row 3 is the translation.
- `0.0f + x` is kept where the unit's code added the zero lane of its constant register, because it turns -0 into +0 and so is not the same as `x`.

The header holds three groups of inline functions. The scalar helpers write the unit's rules out: a quotient whose zero divisor gives `FLT_MAX` with the sign of the quotient (`zgs_vec_quotient`), a root of the magnitude (`zgs_vec_root`), fixed point conversions with saturation (`zgs_vec_to_fixed`, `zgs_vec_from_fixed`), and a maximum and minimum with the unit's comparison. The vector functions load and store 16 bytes of any alignment, add, subtract, multiply, scale, take dot and cross products, lengths and normals. The matrix functions apply a matrix to a vector or a point, multiply and copy matrices, and compute the clip judgement of a point with its history of 24 bits and the corners of a sprite quad.

`engine/support/zgs_vec.c` holds the routines of the resident program, each with explicit operands where the routine used registers:

| Function | Routine |
| --- | --- |
| `zgs_vec_sin`, `zgs_vec_cos` | The sine: the angle is reduced by a whole multiple of pi, then a polynomial of the odd powers up to 9 with the program's fitted coefficients, summed in its order. The cosine is the sine of the angle plus a quarter turn |
| `zgs_vec_matrix_identity`, `zgs_vec_matrix_compose`, `zgs_vec_matrix_transpose`, `zgs_vec_matrix_invert`, `zgs_vec_matrix_scale`, `zgs_vec_matrix_translate` | The matrix routines of the matrix stack, each changing its matrix in place. The inverse handles the 3 × 3 part with a translation |
| `zgs_vec_matrix_rotate_axis`, `zgs_vec_matrix_rotate_x`, `_y`, `_z`, `zgs_vec_matrix_frustum` | Rotations and the frustum |
| `zgs_vec_matrix_project` | The screen point: x and y with 4 fraction bits, z as an integer, w the reciprocal of the transformed w |
| `zgs_vec_project_clip` | The screen point with its clip judgement |
| `zgs_vec_light_matrices` | The normal and colour matrices of a light set from the ambient colour and three parallel lights |

## The system library's vector math

`src/main/xgl_2.c` is built on the vector library. `x1_xglGeometryInit` seeds the vector unit's random generator with 0.1 and resets the integer seed. On the console it then loaded the resident program into the coprocessor, which has no counterpart. `x1_xglSin` and `x1_xglCos` call `zgs_vec_sin` and `zgs_vec_cos`. `x1_xglAtan2` computes the angle from a single precision polynomial in y / x. `x1_F2I` converts with `zrt_float_to_int`, which truncates and saturates by R5.

### The matrix stack

The console kept the current matrix in four registers of the vector unit and the stack in the unit's data memory, as a ring of 32 matrices where a push past the last entry overwrites the first. `x1_xglMatrixStack` (`XglMatrixStack` of `include/main/xgl_2.h`) holds `current`, the 32 `entries` and `top`. `x1_xglMatrixStackPush` copies the current matrix to the top and advances it modulo 32. `x1_xglMatrixStackPop(count)` moves `top` back by `count` modulo 32 and makes that entry current. The ring is kept, not a growing stack, because a push that overruns it overwrites the oldest entry on the console too. The routines that change the current matrix (`Unit`, `Mul`, `Reverse`, `Inverse`, `Scale`, `Trans`, `RotV`, `RotX`, `RotY`, `RotZ`, `Frustum`) call the matching routine of `zgs_vec.c`, and `x1_xglMatrixStackRTPS` projects a point through the current matrix with `zgs_vec_matrix_project`.

### The other libraries

`src/main/matrix_print.c` has the plain matrix and quaternion functions and a second current matrix, `x1_CurMatrix`, which also lived in the vector unit. It is held in a scaled form: rows 0 to 2 carry the rotation in lanes x, y and z and the scale of the row in lane w, and row 3 carries the translation. A rotation such as `x1_CUR_MATRIX_Rx4s` puts the new rotation before those already held, and its angle arrives as the bits of a float in an integer. `src/main/m_math.c` builds on both. Its random helpers scale `x1_xglSRand`, and `x1_MMathCalcRotNear` uses `fmodf` from the host's math library.

## Double precision

The console had no double precision hardware. Its compiler turned double arithmetic into calls of library helpers that computed in software with ordinary rounding to nearest, whatever the float mode, and the game logic calls those helpers by name. The forced header `x1_port.h` maps them to `engine/support/zgs_compat.c`:

- `zgs_dpadd`, `zgs_dpsub`, `zgs_dpmul`, `zgs_dpdiv` and `zgs_dptofp` suspend the console's float mode around the operation and restore it after. Their operands and results are `volatile`, so that the compiler cannot move the operation across the change of mode.
- `zgs_fptodp` and `zgs_litodp` are exact and need no change of mode.
- `zgs_dpcmp` returns -1, 0 or 1, and 1 for an unordered pair.
- `zgs_dptoli` truncates toward zero and saturates at the ends of the 32-bit range, with 0 for a value that is not a number.

Arithmetic in double precision that the game logic writes with the language's operators stands inside `ZGS_DOUBLE`, or `ZGS_DOUBLE_TO_FLOAT` when its value becomes a float. Both suspend the float mode for the whole expression:

```c
ownTotal = ZGS_DOUBLE(ownTotal + price / 10.0 * damage);
b3 = ZGS_DOUBLE_TO_FLOAT(t3 / 6.0);
```

Everything inside is computed as the library did, so arithmetic on floats, which the float unit did, stands in a statement before. A result that is infinite or not a number becomes the largest float, since the float unit reads such a word as a number beyond the host's range.

Math functions that the game logic calls directly, such as `fmodf`, `sinf` or `sqrtf`, come from the host's math library.

## Random numbers

The system library has three generators, kept in `port/x1_random.c`:

| Function | Generator |
| --- | --- |
| `x1_xglRandSeedInit` | Sets the integer seed to 0x12345678 |
| `x1_xglSRand` | seed = seed × 1103515245 + 12345 on a 64-bit seed, returns bits 16 to 30 (15 bits) |
| `x1_xglLRand` | Two steps of the same generator, the first truncated to 32 bits, returning the first value shifted left by 16 plus the second shifted right by 16 |
| `x1_xglFRand`, `x1_xglFSrand` | The vector unit's random register: a 23-bit shift register that shifts left and feeds in the exclusive-or of its bits 4 and 22. Read as a float, its bits are the fraction of a number from 1.0 up to 2.0. Seeding takes the fraction bits of a float |

`zgs_rand` and `zgs_srand` in `engine/support/zgs_compat.c` take the place of the C library's `rand` and `srand`, which a few places of the game logic call, among them the shooting game. They are a 64-bit linear congruential generator (multiplier 6364136223846793005, increment 1) that returns bits 32 to 62. Having its own generator makes a sequence the same on every host, whatever its C library does.

All generators start from fixed seeds, as on the console, so a run that gets the same input draws the same random values. That is part of what lets an automated run be replayed ([automated runs](../guide/automated-runs.md)).

## The graphics card

The base's scene renderer can compute the corners of the models on the graphics card instead of the processor. Its default stage there reproduces the processor's float results bit for bit with integer arithmetic, so the rules of this page hold for the drawn picture as well. See [the scene renderer](../base/render-scene.md) and [rendering](rendering.md#the-flush-and-draw-items).

## Limits

- Math functions of the host's library (`fmodf`, `sinf`, `sqrtf` and the others) round as the host's library does.

## How it is checked

Standalone tests compare the vector library and the resident program's routines with scalar arithmetic that rounds once per operation, the system library's math and the camera, light and studio modules with references in double precision, and the rules of `zgs_console_float.h` with a table of special inputs. A scan of the user's main pack looks for float words with an all-ones exponent, which the host and the console read differently. See [automated checks](../guide/checks.md).
