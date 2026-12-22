// Body (Dynamics/Body.cs) and BodyFactory (Factories/BodyFactory.cs).
#include <stdlib.h>
#include "fs_internal.h"

// Body() (Body.cs:293) with the field initialisers (Body.cs:11-117).
fs_body *fs_body_new(void)
{
	fs_body *b = fs_xcalloc(1, sizeof *b);
	b->moment_of_inertia_ = 1.0f;
	b->inverse_mass = 1.0f;
	b->inverse_moment_of_inertia = 1.0f;
	b->mass = 1.0f;
	b->enabled = true;
	b->linear_drag_coefficient = 0.001f;
	b->quadratic_drag_coefficient = 0.001f;
	b->rotational_drag_coefficient = 0.001f;
	b->minimum_velocity = 55.0f;
	return b;
}

void fs_body_free(fs_body *b)
{
	if (!b) return;
	fs_ptr_list_free(&b->updated_);
	free(b);
}

// Body.Updated(ref position, ref rotation): every subscribed geom, in subscription order.
// The list is re-read per call (C# snapshots the delegate; no handler changes it here).
void fs_body_fire_updated(fs_body *b)
{
	for (int i = 0; i < b->updated_.count; i++)
		fs_geom_update_from_body(b->updated_.items[i], &b->position, &b->rotation);
}

void fs_body_add_updated(fs_body *b, fs_geom *g) { fs_ptr_list_add(&b->updated_, g); }

// Delegate.Remove removes the last matching invocation.
void fs_body_remove_updated(fs_body *b, fs_geom *g)
{
	for (int i = b->updated_.count - 1; i >= 0; i--)
		if (b->updated_.items[i] == g) { fs_ptr_list_remove_at(&b->updated_, i); return; }
}

// Body.Mass setter (Body.cs:121). Does not touch the moment of inertia.
void fs_body_set_mass(fs_body *b, float value)
{
	if (value == 0.0f) { cs_throw("ArgumentException: Mass cannot be 0"); return; }
	b->mass = value;
	if (b->is_static) b->inverse_mass = 0.0f;
	else b->inverse_mass = 1.0f / value;
}

// Body.MomentOfInertia setter (Body.cs:147)
void fs_body_set_moment_of_inertia(fs_body *b, float value)
{
	if (value <= 0.0f) { cs_throw("ArgumentException: Moment of inertia cannot be 0 or less"); return; }
	b->moment_of_inertia_ = value;
	if (b->is_static) b->inverse_moment_of_inertia = 0.0f;
	else b->inverse_moment_of_inertia = 1.0f / value;
}

// Body.IsStatic setter (Body.cs:173)
void fs_body_set_is_static(fs_body *b, bool value)
{
	b->is_static = value;
	if (b->is_static) {
		b->inverse_mass = 0.0f;
		b->inverse_moment_of_inertia = 0.0f;
	} else {
		b->inverse_mass = 1.0f / b->mass;
		b->inverse_moment_of_inertia = 1.0f / b->moment_of_inertia_;
	}
}

// Body.Position setter (Body.cs:195)
void fs_body_set_position(fs_body *b, Vector2 value)
{
	b->position = value;
	fs_body_fire_updated(b);
}

// Body.Rotation setter (Body.cs:216)
void fs_body_set_rotation(fs_body *b, float value)
{
	b->rotation = value;
	int num = cs_f2i(b->rotation / CS_TWO_PI_F);
	if (b->rotation < 0.0f) num--;
	b->rotation -= (float)num * CS_TWO_PI_F;
	b->revolutions_ += num;
	b->total_rotation = b->rotation + (float)b->revolutions_ * CS_TWO_PI_F;
	fs_body_fire_updated(b);
}

// Body.ResetDynamics (Body.cs:383)
void fs_body_reset_dynamics(fs_body *b)
{
	b->linear_velocity.X = 0.0f;
	b->linear_velocity.Y = 0.0f;
	b->previous_linear_velocity_.X = 0.0f;
	b->previous_linear_velocity_.Y = 0.0f;
	b->angular_velocity = 0.0f;
	b->previous_angular_velocity_ = 0.0f;
	b->position.X = 0.0f;
	b->position.Y = 0.0f;
	b->previous_position_.X = 0.0f;
	b->previous_position_.Y = 0.0f;
	b->rotation = 0.0f;
	b->revolutions_ = 0;
	b->total_rotation = 0.0f;
	b->force.X = 0.0f;
	b->force.Y = 0.0f;
	b->torque_ = 0.0f;
	b->impulse.X = 0.0f;
	b->impulse.Y = 0.0f;
	b->linear_drag_.X = 0.0f;
	b->linear_drag_.Y = 0.0f;
	b->rotational_drag_ = 0.0f;
	fs_body_fire_updated(b);
}

// Body.GetBodyMatrix (Body.cs:412/421): Multiply(rotation, translation)
Matrix fs_body_get_body_matrix(const fs_body *b)
{
	Matrix t = matrix_create_translation(b->position.X, b->position.Y, 0.0f);
	Matrix r = matrix_create_rotation_z(b->rotation);
	return matrix_multiply(&r, &t);
}

// Body.GetBodyRotationMatrix (Body.cs:428/435)
Matrix fs_body_get_body_rotation_matrix(const fs_body *b)
{
	return matrix_create_rotation_z(b->rotation);
}

// Body.GetWorldPosition (Body.cs:440/448)
Vector2 fs_body_get_world_position(const fs_body *b, Vector2 local_position)
{
	Matrix m = fs_body_get_body_matrix(b);
	return vec2_transform(local_position, &m);
}

// Body.GetLocalPosition (Body.cs:454/464)
Vector2 fs_body_get_local_position(const fs_body *b, Vector2 world_position)
{
	Matrix r = fs_body_get_body_rotation_matrix(b);
	r = matrix_transpose(&r);
	Vector2 local = vec2_sub(world_position, b->position);
	return vec2_transform(local, &r);
}

// Body.GetVelocityAtWorldOffset (Body.cs:492)
Vector2 fs_body_get_velocity_at_world_offset(const fs_body *b, Vector2 offset)
{
	Vector2 velocity;
	velocity.X = (0.0f - b->angular_velocity) * offset.Y;
	velocity.Y = b->angular_velocity * offset.X;
	velocity.X += b->linear_velocity.X;
	velocity.Y += b->linear_velocity.Y;
	return velocity;
}

// Body.GetVelocityBiasAtWorldOffset (Body.cs:503)
Vector2 fs_body_get_velocity_bias_at_world_offset(const fs_body *b, Vector2 offset)
{
	Vector2 velocity_bias;
	velocity_bias.X = (0.0f - b->angular_velocity_bias) * offset.Y;
	velocity_bias.Y = b->angular_velocity_bias * offset.X;
	velocity_bias.X += b->linear_velocity_bias.X;
	velocity_bias.Y += b->linear_velocity_bias.Y;
	return velocity_bias;
}

// Body.ApplyForce (Body.cs:514/520)
void fs_body_apply_force(fs_body *b, Vector2 amount)
{
	b->force.X += amount.X;
	b->force.Y += amount.Y;
}

// Body.ClearForce (Body.cs:572)
void fs_body_clear_force(fs_body *b)
{
	b->force.X = 0.0f;
	b->force.Y = 0.0f;
}

// Body.ApplyTorque (Body.cs:578)
void fs_body_apply_torque(fs_body *b, float torque) { b->torque_ += torque; }

// Body.ClearTorque (Body.cs:583)
void fs_body_clear_torque(fs_body *b) { b->torque_ = 0.0f; }

// Body.ApplyImpulse (Body.cs:588/596): queued, applied in the next step's ApplyForces.
void fs_body_apply_impulse(fs_body *b, Vector2 amount)
{
	b->impulse.X += amount.X;
	b->impulse.Y += amount.Y;
}

// Body.ApplyImpulses (Body.cs:604)
void fs_body_apply_impulses(fs_body *b)
{
	fs_body_apply_immediate_impulse(b, b->impulse);
	b->impulse.X = 0.0f;
	b->impulse.Y = 0.0f;
}

// Body.ApplyImmediateImpulse (Body.cs:611)
void fs_body_apply_immediate_impulse(fs_body *b, Vector2 amount)
{
	if (!b->is_static) {
		Vector2 dv;
		dv.X = amount.X * b->inverse_mass;
		dv.Y = amount.Y * b->inverse_mass;
		b->linear_velocity.X = dv.X + b->linear_velocity.X;
		b->linear_velocity.Y = dv.Y + b->linear_velocity.Y;
	}
}

// Body.ClearImpulse (Body.cs:622)
void fs_body_clear_impulse(fs_body *b)
{
	b->impulse.X = 0.0f;
	b->impulse.Y = 0.0f;
}

// Body.ApplyAngularImpulse (Body.cs:628/633)
void fs_body_apply_angular_impulse(fs_body *b, float amount)
{
	b->angular_velocity += amount * b->inverse_moment_of_inertia;
}

// Body.IntegrateVelocity (Body.cs:638)
void fs_body_integrate_velocity(fs_body *b, float dt)
{
	b->linear_drag_.X = (0.0f - b->linear_velocity.X) * b->linear_drag_coefficient;
	b->linear_drag_.Y = (0.0f - b->linear_velocity.Y) * b->linear_drag_coefficient;
	if (b->is_quadratic_drag_enabled) {
		float num = b->linear_velocity.X * b->linear_velocity.X + b->linear_velocity.Y * b->linear_velocity.Y;
		b->speed_ = cs_sqrtf(num);
		b->linear_drag_.X += (0.0f - b->speed_) * b->quadratic_drag_coefficient * (float)cs_signf(b->linear_velocity.X);
		b->linear_drag_.Y += (0.0f - b->speed_) * b->quadratic_drag_coefficient * (float)cs_signf(b->linear_velocity.Y);
	}
	fs_body_apply_force(b, b->linear_drag_);
	b->rotational_drag_ = b->angular_velocity * b->angular_velocity * (float)cs_signf(b->angular_velocity);
	b->rotational_drag_ *= 0.0f - b->rotational_drag_coefficient;
	fs_body_apply_torque(b, b->rotational_drag_);
	Vector2 acceleration, dv;
	acceleration.X = b->force.X * b->inverse_mass;
	acceleration.Y = b->force.Y * b->inverse_mass;
	dv.X = acceleration.X * dt;
	dv.Y = acceleration.Y * dt;
	b->previous_linear_velocity_ = b->linear_velocity;
	b->linear_velocity.X = b->previous_linear_velocity_.X + dv.X;
	b->linear_velocity.Y = b->previous_linear_velocity_.Y + dv.Y;
	float dw = b->torque_ * b->inverse_moment_of_inertia * dt;
	b->previous_angular_velocity_ = b->angular_velocity;
	b->angular_velocity = b->previous_angular_velocity_ + dw;
}

// Body.IntegratePosition (Body.cs:667). _changed is never reset (A4): once a body has moved,
// Updated fires on every step.
void fs_body_integrate_position(fs_body *b, float dt)
{
	Vector2 temp_linear_velocity, temp_delta_position;
	temp_linear_velocity.X = b->linear_velocity.X + b->linear_velocity_bias.X;
	temp_linear_velocity.Y = b->linear_velocity.Y + b->linear_velocity_bias.Y;
	temp_delta_position.X = temp_linear_velocity.X * dt;
	temp_delta_position.Y = temp_linear_velocity.Y * dt;
	if (vec2_ne(temp_delta_position, Vector2_Zero)) {
		b->previous_position_ = b->position;
		b->position.X = b->previous_position_.X + temp_delta_position.X;
		b->position.Y = b->previous_position_.Y + temp_delta_position.Y;
		b->changed_ = true;
	}
	b->linear_velocity_bias.X = 0.0f;
	b->linear_velocity_bias.Y = 0.0f;
	float temp_angular_velocity = b->angular_velocity + b->angular_velocity_bias;
	float temp_delta_rotation = temp_angular_velocity * dt;
	if (temp_delta_rotation != 0.0f) {
		b->previous_rotation_ = b->rotation;
		b->rotation = b->previous_rotation_ + temp_delta_rotation;
		b->changed_ = true;
		int num = cs_f2i(b->rotation / CS_TWO_PI_F);
		if (b->rotation < 0.0f) num--;
		b->rotation -= (float)num * CS_TWO_PI_F;
		b->revolutions_ += num;
		b->total_rotation = b->rotation + (float)b->revolutions_ * CS_TWO_PI_F;
	}
	b->angular_velocity_bias = 0.0f;
	if (b->changed_) fs_body_fire_updated(b);
}

// Body.ApplyImpulseAtWorldOffset (Body.cs:709)
void fs_body_apply_impulse_at_world_offset(fs_body *b, Vector2 amount, Vector2 offset)
{
	Vector2 dv;
	dv.X = amount.X * b->inverse_mass;
	dv.Y = amount.Y * b->inverse_mass;
	b->linear_velocity.X = dv.X + b->linear_velocity.X;
	b->linear_velocity.Y = dv.Y + b->linear_velocity.Y;
	float num = offset.X * amount.Y - offset.Y * amount.X;
	num *= b->inverse_moment_of_inertia;
	b->angular_velocity += num;
}

// Body.ApplyBiasImpulseAtWorldOffset (Body.cs:720)
void fs_body_apply_bias_impulse_at_world_offset(fs_body *b, Vector2 impulse_bias, Vector2 offset)
{
	Vector2 dv;
	dv.X = impulse_bias.X * b->inverse_mass;
	dv.Y = impulse_bias.Y * b->inverse_mass;
	b->linear_velocity_bias.X = dv.X + b->linear_velocity_bias.X;
	b->linear_velocity_bias.Y = dv.Y + b->linear_velocity_bias.Y;
	float num = offset.X * impulse_bias.Y - offset.Y * impulse_bias.X;
	num *= b->inverse_moment_of_inertia;
	b->angular_velocity_bias += num;
}

// ---- BodyFactory ------------------------------------------------------------------------------

// BodyFactory.CreateRectangleBody (BodyFactory.cs:27/34)
fs_body *fs_body_factory_create_rectangle_body(fs_physics_simulator *sim, float width, float height, float mass)
{
	if (width <= 0.0f) cs_throw("ArgumentOutOfRangeException: Width must be more than 0");
	if (height <= 0.0f) cs_throw("ArgumentOutOfRangeException: Height must be more than 0");
	if (mass <= 0.0f) cs_throw("ArgumentOutOfRangeException: Mass must be more than 0");
	fs_body *body = fs_body_new();
	fs_body_set_mass(body, mass);
	fs_body_set_moment_of_inertia(body, mass * (width * width + height * height) / 12.0f);
	if (sim) fs_sim_add_body(sim, body);
	return body;
}

// BodyFactory.CreatePolygonBody (BodyFactory.cs:108/115). position is written directly (no Updated).
fs_body *fs_body_factory_create_polygon_body(fs_physics_simulator *sim, const fs_vertices *vertices, float mass)
{
	if (!vertices) cs_throw("ArgumentNullException: Vertices must not be null");
	if (mass <= 0.0f) cs_throw("ArgumentOutOfRangeException: Mass must be more than 0");
	fs_body *body = fs_body_new();
	fs_body_set_mass(body, mass);
	fs_body_set_moment_of_inertia(body, mass * fs_vertices_get_moment_of_inertia(vertices));
	body->position = fs_vertices_get_centroid(vertices);
	if (sim) fs_sim_add_body(sim, body);
	return body;
}

// BodyFactory.CreateBody(mass, momentOfInertia) (BodyFactory.cs:132/139)
fs_body *fs_body_factory_create_body(fs_physics_simulator *sim, float mass, float moment_of_inertia)
{
	if (mass <= 0.0f) cs_throw("ArgumentOutOfRangeException: Mass must be more than 0");
	if (moment_of_inertia <= 0.0f) cs_throw("ArgumentOutOfRangeException: MOI must be more than 0");
	fs_body *body = fs_body_new();
	fs_body_set_mass(body, mass);
	fs_body_set_moment_of_inertia(body, moment_of_inertia);
	if (sim) fs_sim_add_body(sim, body);
	return body;
}
