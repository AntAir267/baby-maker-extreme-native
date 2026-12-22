// AvatarHandler (RenderLibrary/Renderer/AvatarHandler.cs): the pose, placing and camera the game
// gives the Xbox avatar. Drawing it is the platform's (plat_sb_avatar). Matrices as FNA computes
// them; checked against the reference through the draw log (its "A" lines hold every value).
#include <string.h>

#include "engine.h"

float game_avatar_height = 1.7f;   // AvatarDescription.Height, metres [the reference's value; main.c sets an imported avatar's]

static float rad(float degrees) { return (float)3.14159265358979323846 / 180.0f * degrees; }   // MathHelper.ToRadians

static Matrix identity(void) { return (Matrix){ .M11 = 1.0f, .M22 = 1.0f, .M33 = 1.0f, .M44 = 1.0f }; }

static Matrix rot_x(float r)
{
	Matrix m = identity();
	float c = (float)cos((double)r), s = (float)sin((double)r);
	m.M22 = c; m.M23 = s; m.M32 = -s; m.M33 = c;
	return m;
}

static Matrix rot_y(float r)
{
	Matrix m = identity();
	float c = (float)cos((double)r), s = (float)sin((double)r);
	m.M11 = c; m.M13 = -s; m.M31 = s; m.M33 = c;
	return m;
}

static Matrix mul(Matrix a, Matrix b) { return matrix_multiply(&a, &b); }
static Matrix rot_yz(float y, float z) { return mul(rot_y(y), matrix_create_rotation_z(z)); }
static Matrix scale(float s) { return (Matrix){ .M11 = s, .M22 = s, .M33 = s, .M44 = 1.0f }; }

typedef struct { float x, y, z; } V3;
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 cross(V3 a, V3 b) { return (V3){ a.y * b.z - b.y * a.z, -(a.x * b.z - b.x * a.z), a.x * b.y - b.x * a.y }; }
static V3 normalize(V3 v)
{
	float f = 1.0f / (float)sqrt((double)((v.x * v.x) + (v.y * v.y) + (v.z * v.z)));
	return (V3){ v.x * f, v.y * f, v.z * f };
}

static Matrix look_at(V3 pos, V3 target, V3 up)
{
	V3 a = normalize((V3){ pos.x - target.x, pos.y - target.y, pos.z - target.z });
	V3 b = normalize(cross(up, a)), c = cross(a, b);
	return (Matrix){ b.x, c.x, a.x, 0.0f, b.y, c.y, a.y, 0.0f, b.z, c.z, a.z, 0.0f, -dot(b, pos), -dot(c, pos), -dot(a, pos), 1.0f };
}

void avatar_init(AvatarHandler *a, bool male)   // new AvatarHandler(controllerIndex)
{
	memset(a, 0, sizeof *a);
	a->male = male;
	a->height = game_avatar_height;
	for (int i = 0; i < AVATAR_BONES; i++) a->bones[i] = identity();
	a->bones[14] = rot_x(rad(30.0f));
	a->bones[19] = rot_x(rad(-10.0f));
	a->bones[20] = rot_yz(rad(30.0f), rad(-80.0f));
	a->bones[22] = rot_yz(rad(-30.0f), rad(80.0f));
	a->bones[25] = rot_yz(rad(-115.0f), rad(-30.0f));
	a->bones[28] = rot_yz(rad(115.0f), rad(30.0f));
	a->bones[2] = a->bones[3] = rot_x(rad(-140.0f));
	a->bones[6] = a->bones[8] = rot_x(rad(110.0f));
	a->world = mul(mul(matrix_create_translation(0.0f, (0.0f - a->height) / 2.0f, 0.0f), rot_y(rad(90.0f))), matrix_create_rotation_z(rad(45.0f)));
	a->m_bShouldDraw = true;
}

void avatar_set_rotations(AvatarHandler *a, float neck, float arm, float leg, float body, Vector2 position, float depth)
{
	const double two_pi = 3.14159265358979323846 * 2.0;
	a->m_fDepth = depth;
	a->bones[1] = a->bones[5] = rot_x(rad(20.0f));
	while ((double)neck > two_pi) neck -= CS_TWO_PI_F;
	while ((double)neck < -two_pi) neck += CS_TWO_PI_F;
	a->bones[19] = mul(matrix_create_translation(0.0f, -0.1f, 0.0f), rot_x(rad(10.0f) + neck));
	a->bones[20] = rot_yz(rad(30.0f) + arm, rad(-80.0f));
	a->bones[22] = rot_yz(rad(-30.0f) - arm, rad(80.0f));
	a->bones[25] = rot_yz(rad(-115.0f - arm / 10.0f), rad(-30.0f));
	a->bones[28] = rot_yz(rad(115.0f + arm / 10.0f), rad(30.0f));
	a->bones[2] = a->bones[3] = rot_x(rad(-150.0f) + leg);
	a->bones[6] = a->bones[8] = rot_x(rad(150.0f));
	Matrix w = matrix_create_translation(-0.5f, 0.1f - a->height * 0.6f, 0.0f);
	w = mul(w, rot_y(rad(90.0f)));
	w = mul(w, matrix_create_rotation_z(rad(-45.0f) + body));
	w = mul(w, scale(250.0f / a->height));
	w = mul(w, rot_y(rad(3.0f)));
	a->world = mul(w, matrix_create_translation(position.X, position.Y, 0.0f));
}

void avatar_update(AvatarHandler *a)   // the camera: 500 behind the origin, one unit a pixel
{
	a->view = mul(mul(rot_y(rad(0.0f)), rot_x(rad(0.0f))), look_at((V3){ 0.0f, 0.0f, 0.0f - 500.0f }, (V3){ 0.0f, 0.0f, 0.0f }, (V3){ 0.0f, 1.0f, 0.0f }));
	Vector2 d = sr_screen_dim();
	a->projection = (Matrix){ .M11 = 2.0f / d.X, .M22 = 2.0f / d.Y, .M33 = 1.0f / (1.0f - 1000.0f), .M43 = 1.0f / (1.0f - 1000.0f), .M44 = 1.0f };
}
