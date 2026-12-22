// XNA Vector2 / Matrix / MathHelper as FNA computes them (third_party/FNA/src/Vector2.cs, Matrix.cs,
// MathHelper.cs), plus the C# runtime semantics the game and Farseer rely on (casts, Math.Max/Min,
// Math.Sign). Every function keeps FNA's operation order; build with -ffp-contract=off and without
// fast-math, so float32 results match RyuJIT's SSE code bit for bit. Where FNA or C# computes in
// double ((float)Math.Sqrt, (float)Math.Cos, Matrix.Invert), the C code does too.
#pragma once
#include <math.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct { float X, Y; } Vector2;

// Row-major like XNA: M41/M42/M43 hold the translation.
typedef struct {
	float M11, M12, M13, M14;
	float M21, M22, M23, M24;
	float M31, M32, M33, M34;
	float M41, M42, M43, M44;
} Matrix;

// ---- C# runtime helpers ---------------------------------------------------------------------

// (int)f in C#: truncates toward zero; .NET 9+ saturates out-of-range values and maps NaN to 0.
static inline int32_t cs_f2i(float f)
{
	if (f != f) return 0;
	if (f >= 2147483648.0f) return INT32_MAX;
	if (f < -2147483648.0f) return INT32_MIN;
	return (int32_t)f;
}

// (int)d in C# for a double (e.g. (int)Math.Floor(x)), same saturating rules.
static inline int32_t cs_d2i(double d)
{
	if (d != d) return 0;
	if (d >= 2147483648.0) return INT32_MAX;
	if (d <= -2147483649.0) return INT32_MIN;
	return (int32_t)d;
}

// Math.Max(float, float) (.NET Core 3.0+, IEEE 754:2019 maximum: NaN propagates, +0 > -0).
static inline float cs_maxf(float x, float y)
{
	if (x != y) {
		if (!(x != x)) return x < y ? y : x;
		return x;
	}
	return signbit(y) ? x : y;
}

// Math.Min(float, float) (.NET Core 3.0+, IEEE 754:2019 minimum).
static inline float cs_minf(float x, float y)
{
	if (x != y) {
		if (!(x != x)) return x < y ? x : y;
		return x;
	}
	return signbit(x) ? x : y;
}

// Math.Abs(float).
static inline float cs_absf(float x) { return fabsf(x); }

// Hook called where the C# would throw (Math.Sign(NaN), argument checks, list misuse). The default
// prints the message and aborts; a test harness may replace it. Defined in src/farseer/simulator.c.
extern void (*cs_throw)(const char *what);

// Math.Sign(float): -1, 0, 1; throws ArithmeticException on NaN.
static inline int cs_signf(float x)
{
	if (x != x) { cs_throw("ArithmeticException: Math.Sign(NaN)"); return 0; }
	return x > 0.0f ? 1 : (x < 0.0f ? -1 : 0);
}

// (float)Math.Sqrt(x) with x a float: the sum is formed in float, the root in double.
static inline float cs_sqrtf(float x) { return (float)sqrt((double)x); }

// float.MaxValue
#define CS_FLOAT_MAX 3.40282346638528859811704183484516925440e+38f

// (float)Math.PI * 2f, folded by the C# compiler (exact: a doubling).
#define CS_TWO_PI_F ((float)3.14159265358979323846 * 2.0f)

// ---- MathHelper -----------------------------------------------------------------------------

// MathHelper.Lerp (MathHelper.cs:240)
static inline float mathhelper_lerp(float value1, float value2, float amount)
{
	return value1 + (value2 - value1) * amount;
}

// MathHelper.Clamp(float) (MathHelper.cs:151)
static inline float mathhelper_clamp(float value, float min, float max)
{
	if (value > max) value = max;
	if (value < min) value = min;
	return value;
}

// ---- Vector2 --------------------------------------------------------------------------------

static inline Vector2 vec2(float x, float y) { Vector2 v = { x, y }; return v; }

static const Vector2 Vector2_Zero = { 0.0f, 0.0f };

// Vector2.Add
static inline Vector2 vec2_add(Vector2 a, Vector2 b) { return vec2(a.X + b.X, a.Y + b.Y); }
// Vector2.Subtract / operator -
static inline Vector2 vec2_sub(Vector2 a, Vector2 b) { return vec2(a.X - b.X, a.Y - b.Y); }
// Vector2.Multiply(v, float) / operator *(v, float)
static inline Vector2 vec2_mul(Vector2 a, float s) { return vec2(a.X * s, a.Y * s); }
// Vector2.Multiply(v, v)
static inline Vector2 vec2_mulv(Vector2 a, Vector2 b) { return vec2(a.X * b.X, a.Y * b.Y); }
// operator -(v) / Vector2.Negate
static inline Vector2 vec2_neg(Vector2 a) { return vec2(-a.X, -a.Y); }
// operator == / !=
static inline bool vec2_eq(Vector2 a, Vector2 b) { return a.X == b.X && a.Y == b.Y; }
static inline bool vec2_ne(Vector2 a, Vector2 b) { return !(a.X == b.X && a.Y == b.Y); }

// Vector2.Dot (Vector2.cs:310)
static inline float vec2_dot(Vector2 a, Vector2 b) { return (a.X * b.X) + (a.Y * b.Y); }

// Vector2.Length (Vector2.cs:133)
static inline float vec2_length(Vector2 v) { return (float)sqrt((double)((v.X * v.X) + (v.Y * v.Y))); }

// Vector2.LengthSquared
static inline float vec2_length_squared(Vector2 v) { return (v.X * v.X) + (v.Y * v.Y); }

// Vector2.Distance (Vector2.cs:257)
static inline float vec2_distance(Vector2 a, Vector2 b)
{
	float v1 = a.X - b.X, v2 = a.Y - b.Y;
	return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

// Vector2.Normalize (Vector2.cs:429/437): v * (1 / sqrt(len2))
static inline Vector2 vec2_normalize(Vector2 v)
{
	float val = 1.0f / (float)sqrt((double)((v.X * v.X) + (v.Y * v.Y)));
	return vec2(v.X * val, v.Y * val);
}

// Vector2.Lerp (Vector2.cs:344)
static inline Vector2 vec2_lerp(Vector2 a, Vector2 b, float amount)
{
	return vec2(mathhelper_lerp(a.X, b.X, amount), mathhelper_lerp(a.Y, b.Y, amount));
}

// Vector2.Transform(Vector2, Matrix) (Vector2.cs:491)
static inline Vector2 vec2_transform(Vector2 p, const Matrix *m)
{
	float x = (p.X * m->M11) + (p.Y * m->M21) + m->M41;
	float y = (p.X * m->M12) + (p.Y * m->M22) + m->M42;
	return vec2(x, y);
}

// Vector2.TransformNormal (Vector2.cs:651)
static inline Vector2 vec2_transform_normal(Vector2 n, const Matrix *m)
{
	float x = (n.X * m->M11) + (n.Y * m->M21);
	float y = (n.X * m->M12) + (n.Y * m->M22);
	return vec2(x, y);
}

// ---- Matrix ---------------------------------------------------------------------------------

static const Matrix Matrix_Identity = {
	1, 0, 0, 0,
	0, 1, 0, 0,
	0, 0, 1, 0,
	0, 0, 0, 1,
};

// Matrix.CreateRotationZ (Matrix.cs CreateRotationZ(float, out)): cos/sin in double, cast to float.
static inline Matrix matrix_create_rotation_z(float radians)
{
	Matrix result = Matrix_Identity;
	float val1 = (float)cos((double)radians);
	float val2 = (float)sin((double)radians);
	result.M11 = val1;
	result.M12 = val2;
	result.M21 = -val2;
	result.M22 = val1;
	return result;
}

// Matrix.CreateTranslation(float, float, float, out)
static inline Matrix matrix_create_translation(float x, float y, float z)
{
	Matrix r = Matrix_Identity;
	r.M41 = x;
	r.M42 = y;
	r.M43 = z;
	return r;
}

// Matrix.Add(ref, ref, out)
static inline Matrix matrix_add(const Matrix *a, const Matrix *b)
{
	Matrix r;
	r.M11 = a->M11 + b->M11; r.M12 = a->M12 + b->M12; r.M13 = a->M13 + b->M13; r.M14 = a->M14 + b->M14;
	r.M21 = a->M21 + b->M21; r.M22 = a->M22 + b->M22; r.M23 = a->M23 + b->M23; r.M24 = a->M24 + b->M24;
	r.M31 = a->M31 + b->M31; r.M32 = a->M32 + b->M32; r.M33 = a->M33 + b->M33; r.M34 = a->M34 + b->M34;
	r.M41 = a->M41 + b->M41; r.M42 = a->M42 + b->M42; r.M43 = a->M43 + b->M43; r.M44 = a->M44 + b->M44;
	return r;
}

// Matrix.Multiply(ref, ref, out): full 4x4, left to right sums as FNA writes them.
static inline Matrix matrix_multiply(const Matrix *a, const Matrix *b)
{
	Matrix r;
	r.M11 = (a->M11 * b->M11) + (a->M12 * b->M21) + (a->M13 * b->M31) + (a->M14 * b->M41);
	r.M12 = (a->M11 * b->M12) + (a->M12 * b->M22) + (a->M13 * b->M32) + (a->M14 * b->M42);
	r.M13 = (a->M11 * b->M13) + (a->M12 * b->M23) + (a->M13 * b->M33) + (a->M14 * b->M43);
	r.M14 = (a->M11 * b->M14) + (a->M12 * b->M24) + (a->M13 * b->M34) + (a->M14 * b->M44);
	r.M21 = (a->M21 * b->M11) + (a->M22 * b->M21) + (a->M23 * b->M31) + (a->M24 * b->M41);
	r.M22 = (a->M21 * b->M12) + (a->M22 * b->M22) + (a->M23 * b->M32) + (a->M24 * b->M42);
	r.M23 = (a->M21 * b->M13) + (a->M22 * b->M23) + (a->M23 * b->M33) + (a->M24 * b->M43);
	r.M24 = (a->M21 * b->M14) + (a->M22 * b->M24) + (a->M23 * b->M34) + (a->M24 * b->M44);
	r.M31 = (a->M31 * b->M11) + (a->M32 * b->M21) + (a->M33 * b->M31) + (a->M34 * b->M41);
	r.M32 = (a->M31 * b->M12) + (a->M32 * b->M22) + (a->M33 * b->M32) + (a->M34 * b->M42);
	r.M33 = (a->M31 * b->M13) + (a->M32 * b->M23) + (a->M33 * b->M33) + (a->M34 * b->M43);
	r.M34 = (a->M31 * b->M14) + (a->M32 * b->M24) + (a->M33 * b->M34) + (a->M34 * b->M44);
	r.M41 = (a->M41 * b->M11) + (a->M42 * b->M21) + (a->M43 * b->M31) + (a->M44 * b->M41);
	r.M42 = (a->M41 * b->M12) + (a->M42 * b->M22) + (a->M43 * b->M32) + (a->M44 * b->M42);
	r.M43 = (a->M41 * b->M13) + (a->M42 * b->M23) + (a->M43 * b->M33) + (a->M44 * b->M43);
	r.M44 = (a->M41 * b->M14) + (a->M42 * b->M24) + (a->M43 * b->M34) + (a->M44 * b->M44);
	return r;
}

// Matrix.Transpose(ref, out)
static inline Matrix matrix_transpose(const Matrix *m)
{
	Matrix r;
	r.M11 = m->M11; r.M12 = m->M21; r.M13 = m->M31; r.M14 = m->M41;
	r.M21 = m->M12; r.M22 = m->M22; r.M23 = m->M32; r.M24 = m->M42;
	r.M31 = m->M13; r.M32 = m->M23; r.M33 = m->M33; r.M34 = m->M43;
	r.M41 = m->M14; r.M42 = m->M24; r.M43 = m->M34; r.M44 = m->M44;
	return r;
}

// Matrix.Invert(ref, out) exactly as FNA: 2x2 sub-determinants in double rounded to float,
// cofactors in double rounded to float, 1/det in double rounded to float, then each entry.
static inline Matrix matrix_invert(const Matrix *m)
{
	float num1 = m->M11, num2 = m->M12, num3 = m->M13, num4 = m->M14;
	float num5 = m->M21, num6 = m->M22, num7 = m->M23, num8 = m->M24;
	float num9 = m->M31, num10 = m->M32, num11 = m->M33, num12 = m->M34;
	float num13 = m->M41, num14 = m->M42, num15 = m->M43, num16 = m->M44;
	typedef double D;
	float num17 = (float)((D)num11 * (D)num16 - (D)num12 * (D)num15);
	float num18 = (float)((D)num10 * (D)num16 - (D)num12 * (D)num14);
	float num19 = (float)((D)num10 * (D)num15 - (D)num11 * (D)num14);
	float num20 = (float)((D)num9 * (D)num16 - (D)num12 * (D)num13);
	float num21 = (float)((D)num9 * (D)num15 - (D)num11 * (D)num13);
	float num22 = (float)((D)num9 * (D)num14 - (D)num10 * (D)num13);
	float num23 = (float)((D)num6 * (D)num17 - (D)num7 * (D)num18 + (D)num8 * (D)num19);
	float num24 = (float)-((D)num5 * (D)num17 - (D)num7 * (D)num20 + (D)num8 * (D)num21);
	float num25 = (float)((D)num5 * (D)num18 - (D)num6 * (D)num20 + (D)num8 * (D)num22);
	float num26 = (float)-((D)num5 * (D)num19 - (D)num6 * (D)num21 + (D)num7 * (D)num22);
	float num27 = (float)(1.0 / ((D)num1 * (D)num23 + (D)num2 * (D)num24 + (D)num3 * (D)num25 + (D)num4 * (D)num26));
	Matrix r;
	r.M11 = num23 * num27;
	r.M21 = num24 * num27;
	r.M31 = num25 * num27;
	r.M41 = num26 * num27;
	r.M12 = (float)(-((D)num2 * (D)num17 - (D)num3 * (D)num18 + (D)num4 * (D)num19) * (D)num27);
	r.M22 = (float)(((D)num1 * (D)num17 - (D)num3 * (D)num20 + (D)num4 * (D)num21) * (D)num27);
	r.M32 = (float)(-((D)num1 * (D)num18 - (D)num2 * (D)num20 + (D)num4 * (D)num22) * (D)num27);
	r.M42 = (float)(((D)num1 * (D)num19 - (D)num2 * (D)num21 + (D)num3 * (D)num22) * (D)num27);
	float num28 = (float)((D)num7 * (D)num16 - (D)num8 * (D)num15);
	float num29 = (float)((D)num6 * (D)num16 - (D)num8 * (D)num14);
	float num30 = (float)((D)num6 * (D)num15 - (D)num7 * (D)num14);
	float num31 = (float)((D)num5 * (D)num16 - (D)num8 * (D)num13);
	float num32 = (float)((D)num5 * (D)num15 - (D)num7 * (D)num13);
	float num33 = (float)((D)num5 * (D)num14 - (D)num6 * (D)num13);
	r.M13 = (float)(((D)num2 * (D)num28 - (D)num3 * (D)num29 + (D)num4 * (D)num30) * (D)num27);
	r.M23 = (float)(-((D)num1 * (D)num28 - (D)num3 * (D)num31 + (D)num4 * (D)num32) * (D)num27);
	r.M33 = (float)(((D)num1 * (D)num29 - (D)num2 * (D)num31 + (D)num4 * (D)num33) * (D)num27);
	r.M43 = (float)(-((D)num1 * (D)num30 - (D)num2 * (D)num32 + (D)num3 * (D)num33) * (D)num27);
	float num34 = (float)((D)num7 * (D)num12 - (D)num8 * (D)num11);
	float num35 = (float)((D)num6 * (D)num12 - (D)num8 * (D)num10);
	float num36 = (float)((D)num6 * (D)num11 - (D)num7 * (D)num10);
	float num37 = (float)((D)num5 * (D)num12 - (D)num8 * (D)num9);
	float num38 = (float)((D)num5 * (D)num11 - (D)num7 * (D)num9);
	float num39 = (float)((D)num5 * (D)num10 - (D)num6 * (D)num9);
	r.M14 = (float)(-((D)num2 * (D)num34 - (D)num3 * (D)num35 + (D)num4 * (D)num36) * (D)num27);
	r.M24 = (float)(((D)num1 * (D)num34 - (D)num3 * (D)num37 + (D)num4 * (D)num38) * (D)num27);
	r.M34 = (float)(-((D)num1 * (D)num35 - (D)num2 * (D)num37 + (D)num4 * (D)num39) * (D)num27);
	r.M44 = (float)(((D)num1 * (D)num36 - (D)num2 * (D)num38 + (D)num3 * (D)num39) * (D)num27);
	return r;
}
