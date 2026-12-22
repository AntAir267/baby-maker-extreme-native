// Joint (Dynamics.Joints/Joint.cs), RevoluteJoint (RevoluteJoint.cs), AngleJoint (AngleJoint.cs)
// and JointFactory (Factories/JointFactory.cs). Broke/JointUpdated events have no subscribers in
// the game and are left out.
#include <stdlib.h>
#include "fs_internal.h"

// Joint field initialisers (Joint.cs:10-16)
static fs_joint *joint_alloc(fs_joint_type type)
{
	fs_joint *j = fs_xcalloc(1, sizeof *j);
	j->type = type;
	j->bias_factor = 0.2f;
	j->breakpoint = CS_FLOAT_MAX;
	j->enabled = true;
	j->max_impulse_ = CS_FLOAT_MAX;   // AngleJoint._maxImpulse (AngleJoint.cs:15)
	return j;
}

// RevoluteJoint(Body, Body, Vector2 anchor) (RevoluteJoint.cs:134)
fs_joint *fs_revolute_joint_new(fs_body *body1, fs_body *body2, Vector2 anchor)
{
	fs_joint *j = joint_alloc(FS_JOINT_REVOLUTE);
	j->body1 = body1;
	j->body2 = body2;
	j->anchor_ = anchor;
	j->local_anchor1_ = fs_body_get_local_position(body1, anchor);
	j->local_anchor2_ = fs_body_get_local_position(body2, anchor);
	j->accumulated_impulse_ = Vector2_Zero;
	return j;
}

// AngleJoint(Body, Body) (AngleJoint.cs:79)
fs_joint *fs_angle_joint_new(fs_body *body1, fs_body *body2)
{
	fs_joint *j = joint_alloc(FS_JOINT_ANGLE);
	j->body1 = body1;
	j->body2 = body2;
	return j;
}

void fs_joint_free(fs_joint *j) { free(j); }

// RevoluteJoint.Anchor setter (RevoluteJoint.cs:93)
void fs_revolute_joint_set_anchor(fs_joint *j, Vector2 value)
{
	j->anchor_ = value;
	j->local_anchor1_ = fs_body_get_local_position(j->body1, j->anchor_);
	j->local_anchor2_ = fs_body_get_local_position(j->body2, j->anchor_);
}

// RevoluteJoint.CurrentAnchor getter (RevoluteJoint.cs:107)
Vector2 fs_revolute_joint_get_current_anchor(fs_joint *j)
{
	return vec2_add(j->body1->position, j->r1_);
}

// RevoluteJoint.Validate / AngleJoint.Validate (RevoluteJoint.cs:169, AngleJoint.cs:92):
// Dispose() = IsDisposed = true (Joint.cs:58).
void fs_joint_validate(fs_joint *j)
{
	if (j->body1->is_disposed_ || j->body2->is_disposed_) j->is_disposed_ = true;
}

// RevoluteJoint.PreStep (RevoluteJoint.cs:177) incl. MatrixInvert2D (:223)
static void revolute_pre_step(fs_joint *j, float inverse_dt)
{
	fs_body *b1 = j->body1, *b2 = j->body2;
	if ((!b1->is_static || !b2->is_static) && (b1->enabled || b2->enabled)) {
		j->body1_inverse_mass_ = b1->inverse_mass;
		j->body1_inverse_moment_of_inertia_ = b1->inverse_moment_of_inertia;
		j->body2_inverse_mass_ = b2->inverse_mass;
		j->body2_inverse_moment_of_inertia_ = b2->inverse_moment_of_inertia;
		Matrix m1 = fs_body_get_body_matrix(b1);
		Matrix m2 = fs_body_get_body_matrix(b2);
		j->r1_ = vec2_transform_normal(j->local_anchor1_, &m1);
		j->r2_ = vec2_transform_normal(j->local_anchor2_, &m2);
		Vector2 r1 = j->r1_, r2 = j->r2_;
		float i1 = j->body1_inverse_moment_of_inertia_, i2 = j->body2_inverse_moment_of_inertia_;
		// _k1, _k2, _k3 (only the 2x2 part is ever non-zero or read)
		float k1_11 = j->body1_inverse_mass_ + j->body2_inverse_mass_;
		float k1_12 = 0.0f;
		float k1_21 = 0.0f;
		float k1_22 = j->body1_inverse_mass_ + j->body2_inverse_mass_;
		float k2_11 = i1 * r1.Y * r1.Y;
		float k2_12 = (0.0f - i1) * r1.X * r1.Y;
		float k2_21 = (0.0f - i1) * r1.X * r1.Y;
		float k2_22 = i1 * r1.X * r1.X;
		float k3_11 = i2 * r2.Y * r2.Y;
		float k3_12 = (0.0f - i2) * r2.X * r2.Y;
		float k3_21 = (0.0f - i2) * r2.X * r2.Y;
		float k3_22 = i2 * r2.X * r2.X;
		// Matrix.Add(k1, k2) then + k3
		float k11 = (k1_11 + k2_11) + k3_11;
		float k12 = (k1_12 + k2_12) + k3_12;
		float k21 = (k1_21 + k2_21) + k3_21;
		float k22 = (k1_22 + k2_22) + k3_22;
		// Softness goes on M11 and M12 (not M22): kept as in the C# (A4)
		k11 += j->softness;
		k12 += j->softness;
		// MatrixInvert2D (RevoluteJoint.cs:223)
		float num = k11 * k22 - k12 * k21;
		num = 1.0f / num;
		Matrix b = { 0 };
		b.M11 = num * k22;
		b.M12 = (0.0f - num) * k12;
		b.M21 = (0.0f - num) * k21;
		b.M22 = num * k11;
		j->matrix_ = b;
		Vector2 t1 = vec2_add(b1->position, j->r1_);
		Vector2 t2 = vec2_add(b2->position, j->r2_);
		Vector2 t3 = vec2_sub(t2, t1);
		j->velocity_bias_ = vec2_mul(t3, (0.0f - j->bias_factor) * inverse_dt);
		j->joint_error = vec2_length(t3);
		fs_body_apply_immediate_impulse(b2, j->accumulated_impulse_);
		float f = fs_calculator_cross(j->r2_, j->accumulated_impulse_);
		fs_body_apply_angular_impulse(b2, f);
		t1 = vec2_mul(j->accumulated_impulse_, -1.0f);
		fs_body_apply_immediate_impulse(b1, t1);
		f = fs_calculator_cross(j->r1_, j->accumulated_impulse_);
		fs_body_apply_angular_impulse(b1, 0.0f - f);
	}
}

// AngleJoint.PreStep (AngleJoint.cs:100)
static void angle_pre_step(fs_joint *j, float inverse_dt)
{
	fs_body *b1 = j->body1, *b2 = j->body2;
	if ((!b1->is_static || !b2->is_static) && (b1->enabled || b2->enabled)) {
		j->joint_error = b2->total_rotation - b1->total_rotation - j->target_angle_;
		j->angle_velocity_bias_ = (0.0f - j->bias_factor) * inverse_dt * j->joint_error;
		j->mass_factor_ = (1.0f - j->softness) / (b1->inverse_moment_of_inertia + b2->inverse_moment_of_inertia);
	}
}

void fs_joint_pre_step(fs_joint *j, float inverse_dt)
{
	if (j->type == FS_JOINT_REVOLUTE) revolute_pre_step(j, inverse_dt);
	else angle_pre_step(j, inverse_dt);
}

// Joint.Update (Joint.cs:46): breakpoint check (NaN error also breaks the joint).
static void joint_base_update(fs_joint *j)
{
	if (j->enabled && !(cs_absf(j->joint_error) <= j->breakpoint))
		j->enabled = false;   // Broke event: no subscribers
}

// RevoluteJoint.Update (RevoluteJoint.cs:240)
static void revolute_update(fs_joint *j)
{
	joint_base_update(j);
	fs_body *b1 = j->body1, *b2 = j->body2;
	if ((b1->is_static && b2->is_static) || (!b1->enabled && !b2->enabled)) return;
	Vector2 t1, t2, t3, t4, dv, dv_bias, impulse;
	t1.X = (0.0f - b2->angular_velocity) * j->r2_.Y;
	t1.Y = b2->angular_velocity * j->r2_.X;
	t2.X = (0.0f - b1->angular_velocity) * j->r1_.Y;
	t2.Y = b1->angular_velocity * j->r1_.X;
	t3.X = b2->linear_velocity.X + t1.X;
	t3.Y = b2->linear_velocity.Y + t1.Y;
	t4.X = b1->linear_velocity.X + t2.X;
	t4.Y = b1->linear_velocity.Y + t2.Y;
	dv.X = t3.X - t4.X;
	dv.Y = t3.Y - t4.Y;
	t1.X = j->velocity_bias_.X - dv.X;
	t1.Y = j->velocity_bias_.Y - dv.Y;
	t2.X = j->accumulated_impulse_.X * j->softness;
	t2.Y = j->accumulated_impulse_.Y * j->softness;
	dv_bias.X = t1.X - t2.X;
	dv_bias.Y = t1.Y - t2.Y;
	const Matrix *m = &j->matrix_;
	float x = dv_bias.X * m->M11 + dv_bias.Y * m->M21 + m->M41;
	float y = dv_bias.X * m->M12 + dv_bias.Y * m->M22 + m->M42;
	impulse.X = x;
	impulse.Y = y;
	j->accumulated_impulse_.X += impulse.X;
	j->accumulated_impulse_.Y += impulse.Y;
	if (vec2_ne(impulse, Vector2_Zero)) {
		dv.X = impulse.X * b2->inverse_mass;
		dv.Y = impulse.Y * b2->inverse_mass;
		b2->linear_velocity.X = dv.X + b2->linear_velocity.X;
		b2->linear_velocity.Y = dv.Y + b2->linear_velocity.Y;
		float f = j->r2_.X * impulse.Y - j->r2_.Y * impulse.X;
		b2->angular_velocity += f * b2->inverse_moment_of_inertia;
		t1.X = impulse.X * -1.0f;
		t1.Y = impulse.Y * -1.0f;
		dv.X = t1.X * b1->inverse_mass;
		dv.Y = t1.Y * b1->inverse_mass;
		b1->linear_velocity.X = dv.X + b1->linear_velocity.X;
		b1->linear_velocity.Y = dv.Y + b1->linear_velocity.Y;
		f = j->r1_.X * impulse.Y - j->r1_.Y * impulse.X;
		f = 0.0f - f;
		b1->angular_velocity += f * b1->inverse_moment_of_inertia;
		// JointUpdated event: no subscribers
	}
}

// AngleJoint.Update (AngleJoint.cs:110)
static void angle_update(fs_joint *j)
{
	joint_base_update(j);
	fs_body *b1 = j->body1, *b2 = j->body2;
	if ((b1->is_static && b2->is_static) || (!b1->enabled && !b2->enabled)) return;
	float num = (j->angle_velocity_bias_ - b2->angular_velocity + b1->angular_velocity) * j->mass_factor_;
	if (num != 0.0f) {
		b1->angular_velocity -= b1->inverse_moment_of_inertia * (float)cs_signf(num) * cs_minf(cs_absf(num), j->max_impulse_);
		b2->angular_velocity += b2->inverse_moment_of_inertia * (float)cs_signf(num) * cs_minf(cs_absf(num), j->max_impulse_);
		// JointUpdated event: no subscribers
	}
}

void fs_joint_update(fs_joint *j)
{
	if (j->type == FS_JOINT_REVOLUTE) revolute_update(j);
	else angle_update(j);
}

// JointFactory.CreateRevoluteJoint (JointFactory.cs:27/35)
fs_joint *fs_joint_factory_create_revolute_joint(fs_physics_simulator *sim, fs_body *body1, fs_body *body2, Vector2 initial_anchor_position)
{
	fs_joint *j = fs_revolute_joint_new(body1, body2, initial_anchor_position);
	if (sim) fs_sim_add_joint(sim, j);
	return j;
}

// JointFactory.CreateAngleJoint (JointFactory.cs:92/99)
fs_joint *fs_joint_factory_create_angle_joint(fs_physics_simulator *sim, fs_body *body1, fs_body *body2)
{
	fs_joint *j = fs_angle_joint_new(body1, body2);
	if (sim) fs_sim_add_joint(sim, j);
	return j;
}
