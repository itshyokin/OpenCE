/*
RIGID.C

See rigid.h: Box3D (port/third_party/box3d) for the game's own code, which is
C89 of another ABI.
*/

#include "rigid.h"

#include <string.h>

#if !defined(__aarch64__)

#include "box3d/box3d.h"

/* a world unit is ten feet */
#define UNITS_PER_METER 0.328084f
#define SUBSTEPS 6

static b3WorldId world;
static int there;

static b3Vec3 vector(float const *v)
{
	b3Vec3 out = { v[0], v[1], v[2] };

	return out;
}

static b3Quat rotation(struct rigid_pose const *pose)
{
	b3Matrix3 matrix;

	matrix.cx = vector(pose->forward);
	matrix.cy = vector(pose->left);
	matrix.cz = vector(pose->up);
	return b3NormalizeQuat(b3MakeQuatFromMatrix(&matrix));
}

static b3Transform transform(struct rigid_pose const *pose)
{
	b3Transform out;

	out.p = vector(pose->position);
	out.q = rotation(pose);
	return out;
}

/* a joint's frame: Box3D's balls turn around z, ours around forward */
static b3Transform ball_frame(struct rigid_pose const *pose)
{
	struct rigid_pose turned = *pose;

	memcpy(turned.forward, pose->left, sizeof(turned.forward));
	memcpy(turned.left, pose->up, sizeof(turned.left));
	memcpy(turned.up, pose->forward, sizeof(turned.up));
	return transform(&turned);
}

/* (there are never 65536 bodies) */
static b3BodyId body_id(unsigned body)
{
	b3BodyId id = { (int32_t)(body >> 16), 0, (uint16_t)body };

	id.world0 = (uint16_t)(world.index1 - 1);
	return id;
}

static int valid(unsigned body)
{
	return there && body && b3Body_IsValid(body_id(body));
}

int rigid_world_new(float gravity)
{
	b3WorldDef def;

	rigid_world_free();
	b3SetLengthUnitsPerMeter(UNITS_PER_METER);
	def = b3DefaultWorldDef();
	def.gravity = (b3Vec3){ 0.0f, 0.0f, -gravity };
	def.workerCount = 1;
	world = b3CreateWorld(&def);
	there = b3World_IsValid(world);
	return there;
}

void rigid_world_free(void)
{
	if (there)
		b3DestroyWorld(world);
	there = 0;
}

int rigid_world_there(void)
{
	return there;
}

void rigid_step(float seconds)
{
	if (there)
		b3World_Step(world, seconds, SUBSTEPS);
}

/* ---------- shapes */

void *rigid_hull_new(float const *points, int count)
{
	return b3CreateHull((b3Vec3 const *)points, count, 24);
}

void rigid_hull_free(void *hull)
{
	if (hull)
		b3DestroyHull(hull);
}

void *rigid_mesh_new(float const *points, int count, int const *triangles, int triangle_count)
{
	b3MeshDef def;

	if (count < 3 || triangle_count < 1)
		return NULL;
	memset(&def, 0, sizeof(def));
	def.vertices = (b3Vec3 *)points;
	def.indices = (int32_t *)triangles;
	def.vertexCount = count;
	def.triangleCount = triangle_count;
	def.identifyEdges = true;
	return b3CreateMesh(&def, NULL, 0);
}

void rigid_mesh_free(void *mesh)
{
	if (mesh)
		b3DestroyMesh(mesh);
}

/* ---------- bodies */

enum
{
	LAYER_WORLD = 1,
	LAYER_CRATE = 2,
	LAYER_PUSHER = 4,
	KIND_BITS = 2
};

/* (the kind and the group are the user data, for the shapes made later) */
static b3ShapeDef shape_def(b3BodyId id, float density, float friction)
{
	b3ShapeDef def = b3DefaultShapeDef();
	int data = (int)(intptr_t)b3Body_GetUserData(id), kind = data & ((1 << KIND_BITS) - 1);

	def.density = density;
	def.baseMaterial.friction = friction;
	def.filter.groupIndex = -(data >> KIND_BITS);
	def.filter.categoryBits = kind == _rigid_crate ? LAYER_CRATE : kind == _rigid_kinematic ? LAYER_PUSHER : LAYER_WORLD;
	def.filter.maskBits = kind == _rigid_crate ? LAYER_WORLD | LAYER_CRATE | LAYER_PUSHER :
		kind == _rigid_kinematic ? LAYER_CRATE : LAYER_WORLD | LAYER_CRATE;
	return def;
}

unsigned rigid_body_new(int kind, struct rigid_pose const *pose, int group)
{
	b3BodyDef def = b3DefaultBodyDef();
	b3BodyId id;

	if (!there)
		return 0;
	def.type = kind == _rigid_static ? b3_staticBody : kind == _rigid_kinematic ? b3_kinematicBody : b3_dynamicBody;
	def.position = b3ToPos(vector(pose->position));
	def.rotation = rotation(pose);
	def.userData = (void *)(intptr_t)(group << KIND_BITS | kind);
	id = b3CreateBody(world, &def);
	return (unsigned)id.index1 << 16 | id.generation;
}

void rigid_body_free(unsigned body)
{
	if (valid(body))
		b3DestroyBody(body_id(body));
}

void rigid_body_add_hull(unsigned body, void const *hull, struct rigid_pose const *local, float density, float friction)
{
	b3BodyId id = body_id(body);
	b3ShapeDef def;

	if (!valid(body) || !hull)
		return;
	def = shape_def(id, density, friction);
	b3CreateTransformedHullShape(id, &def, hull, transform(local), (b3Vec3){ 1.0f, 1.0f, 1.0f });
}

void rigid_body_add_sphere(unsigned body, float const *center, float radius, float density, float friction)
{
	b3BodyId id = body_id(body);
	b3ShapeDef def;
	b3Sphere sphere;

	if (!valid(body))
		return;
	def = shape_def(id, density, friction);
	sphere.center = vector(center);
	sphere.radius = radius;
	b3CreateSphereShape(id, &def, &sphere);
}

void rigid_body_add_capsule(unsigned body, float const *bottom, float const *top, float radius, float friction)
{
	b3BodyId id = body_id(body);
	b3ShapeDef def;
	b3Capsule capsule;

	if (!valid(body))
		return;
	def = shape_def(id, 0.0f, friction);
	capsule.center1 = vector(bottom);
	capsule.center2 = vector(top);
	capsule.radius = radius;
	b3CreateCapsuleShape(id, &def, &capsule);
}

void rigid_body_bullet(unsigned body)
{
	if (valid(body))
		b3Body_SetBullet(body_id(body), true);
}

void rigid_body_add_mesh(unsigned body, void const *mesh)
{
	b3BodyId id = body_id(body);
	b3ShapeDef def;

	if (!valid(body) || !mesh)
		return;
	def = shape_def(id, 0.0f, 0.8f);
	def.invokeContactCreation = true;
	b3CreateMeshShape(id, &def, mesh, (b3Vec3){ 1.0f, 1.0f, 1.0f });
}

void rigid_body_damping(unsigned body, float linear, float angular)
{
	if (valid(body))
	{
		b3Body_SetLinearDamping(body_id(body), linear);
		b3Body_SetAngularDamping(body_id(body), angular);
	}
}

float rigid_body_mass(unsigned body)
{
	return valid(body) ? b3Body_GetMass(body_id(body)) : 0.0f;
}

int rigid_body_awake(unsigned body)
{
	return valid(body) && b3Body_IsAwake(body_id(body));
}

void rigid_body_wake(unsigned body)
{
	if (valid(body))
		b3Body_SetAwake(body_id(body), true);
}

static void store(float *out, b3Vec3 v)
{
	out[0] = v.x;
	out[1] = v.y;
	out[2] = v.z;
}

void rigid_body_pose(unsigned body, struct rigid_pose *pose)
{
	b3WorldTransform now;
	b3Matrix3 matrix;

	if (!valid(body))
		return;
	now = b3Body_GetTransform(body_id(body));
	matrix = b3MakeMatrixFromQuat(now.q);
	store(pose->position, b3ToVec3(now.p));
	store(pose->forward, matrix.cx);
	store(pose->left, matrix.cy);
	store(pose->up, matrix.cz);
}

void rigid_body_place(unsigned body, struct rigid_pose const *pose)
{
	if (valid(body))
		b3Body_SetTransform(body_id(body), b3ToPos(vector(pose->position)), rotation(pose));
}

void rigid_body_move(unsigned body, struct rigid_pose const *pose, float seconds)
{
	b3WorldTransform target;

	if (!valid(body))
		return;
	target.p = b3ToPos(vector(pose->position));
	target.q = rotation(pose);
	b3Body_SetTargetTransform(body_id(body), target, seconds, true);
}

void rigid_body_velocity(unsigned body, float *linear, float *angular)
{
	if (!valid(body))
		return;
	store(linear, b3Body_GetLinearVelocity(body_id(body)));
	store(angular, b3Body_GetAngularVelocity(body_id(body)));
}

void rigid_body_set_velocity(unsigned body, float const *linear, float const *angular)
{
	if (!valid(body))
		return;
	b3Body_SetLinearVelocity(body_id(body), vector(linear));
	b3Body_SetAngularVelocity(body_id(body), vector(angular));
}

void rigid_body_push(unsigned body, float const *impulse, float const *point)
{
	if (valid(body))
		b3Body_ApplyLinearImpulse(body_id(body), vector(impulse), b3ToPos(vector(point)), true);
}

/* ---------- joints */

void rigid_joint_hinge(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float low, float high, float friction)
{
	b3RevoluteJointDef def = b3DefaultRevoluteJointDef();

	if (!valid(body0) || !valid(body1))
		return;
	def.base.bodyIdA = body_id(body0);
	def.base.bodyIdB = body_id(body1);
	def.base.localFrameA = transform(local0);
	def.base.localFrameB = transform(local1);
	def.enableLimit = true;
	def.lowerAngle = low;
	def.upperAngle = high;
	def.enableMotor = friction > 0.0f;
	def.maxMotorTorque = friction;
	b3CreateRevoluteJoint(world, &def);
}

void rigid_joint_ball(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float cone, float twist, float friction)
{
	b3SphericalJointDef def = b3DefaultSphericalJointDef();

	if (!valid(body0) || !valid(body1))
		return;
	def.base.bodyIdA = body_id(body0);
	def.base.bodyIdB = body_id(body1);
	def.base.localFrameA = ball_frame(local0);
	def.base.localFrameB = ball_frame(local1);
	def.enableConeLimit = true;
	def.coneAngle = cone;
	def.enableTwistLimit = true;
	def.lowerTwistAngle = -twist;
	def.upperTwistAngle = twist;
	def.enableMotor = friction > 0.0f;
	def.maxMotorTorque = friction;
	b3CreateSphericalJoint(world, &def);
}

#else

/* (the 64-bit guest is built without Box3D) */
int rigid_world_new(float gravity) { (void)gravity; return 0; }
void rigid_world_free(void) {}
int rigid_world_there(void) { return 0; }
void rigid_step(float seconds) { (void)seconds; }
void *rigid_hull_new(float const *points, int count) { (void)points; (void)count; return 0; }
void rigid_hull_free(void *hull) { (void)hull; }
void *rigid_mesh_new(float const *points, int count, int const *triangles, int triangle_count)
{ (void)points; (void)count; (void)triangles; (void)triangle_count; return 0; }
void rigid_mesh_free(void *mesh) { (void)mesh; }
unsigned rigid_body_new(int kind, struct rigid_pose const *pose, int group) { (void)kind; (void)pose; (void)group; return 0; }
void rigid_body_free(unsigned body) { (void)body; }
void rigid_body_add_hull(unsigned body, void const *hull, struct rigid_pose const *local, float density, float friction)
{ (void)body; (void)hull; (void)local; (void)density; (void)friction; }
void rigid_body_add_sphere(unsigned body, float const *center, float radius, float density, float friction)
{ (void)body; (void)center; (void)radius; (void)density; (void)friction; }
void rigid_body_add_capsule(unsigned body, float const *bottom, float const *top, float radius, float friction)
{ (void)body; (void)bottom; (void)top; (void)radius; (void)friction; }
void rigid_body_add_mesh(unsigned body, void const *mesh) { (void)body; (void)mesh; }
void rigid_body_bullet(unsigned body) { (void)body; }
void rigid_body_damping(unsigned body, float linear, float angular) { (void)body; (void)linear; (void)angular; }
float rigid_body_mass(unsigned body) { (void)body; return 0; }
int rigid_body_awake(unsigned body) { (void)body; return 0; }
void rigid_body_wake(unsigned body) { (void)body; }
void rigid_body_pose(unsigned body, struct rigid_pose *pose) { (void)body; (void)pose; }
void rigid_body_place(unsigned body, struct rigid_pose const *pose) { (void)body; (void)pose; }
void rigid_body_move(unsigned body, struct rigid_pose const *pose, float seconds) { (void)body; (void)pose; (void)seconds; }
void rigid_body_velocity(unsigned body, float *linear, float *angular) { (void)body; (void)linear; (void)angular; }
void rigid_body_set_velocity(unsigned body, float const *linear, float const *angular) { (void)body; (void)linear; (void)angular; }
void rigid_body_push(unsigned body, float const *impulse, float const *point) { (void)body; (void)impulse; (void)point; }
void rigid_joint_hinge(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float low, float high, float friction)
{ (void)body0; (void)body1; (void)local0; (void)local1; (void)low; (void)high; (void)friction; }
void rigid_joint_ball(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float cone, float twist, float friction)
{ (void)body0; (void)body1; (void)local0; (void)local1; (void)cone; (void)twist; (void)friction; }

#endif
