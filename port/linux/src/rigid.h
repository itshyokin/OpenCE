/*
RIGID.H

Rigid bodies: what the game's own code asks of Box3D (rigid.c). A pose is a
node's matrix without its scale: where it is, and its forward (x), left (y) and
up (z). Lengths are the game's world units, and times are seconds.
*/

#ifndef RIGID_H
#define RIGID_H

struct rigid_pose
{
	float position[3], forward[3], left[3], up[3];
};

enum
{
	_rigid_static,
	/* it goes where it is moved, and pushes crates alone */
	_rigid_kinematic,
	_rigid_dynamic,
	/* a dynamic one, which what is kinematic pushes */
	_rigid_crate
};

/* one world. rigid_step makes `seconds` pass */
int rigid_world_new(float gravity);
void rigid_world_free(void);
int rigid_world_there(void);
void rigid_step(float seconds);

/* shapes, which the caller frees after the bodies that have them. A hull is
the convex one around the points; a mesh is for static bodies, and each
triangle is solid on the side that its points go around counterclockwise. Both
are NULL when there is nothing to make one of */
void *rigid_hull_new(float const *points, int count);
void rigid_hull_free(void *hull);
void *rigid_mesh_new(float const *points, int count, int const *triangles, int triangle_count);
void rigid_mesh_free(void *mesh);

/* a body, or 0. Bodies of one group other than 0 pass through each other */
unsigned rigid_body_new(int kind, struct rigid_pose const *pose, int group);
void rigid_body_free(unsigned body);
void rigid_body_add_hull(unsigned body, void const *hull, struct rigid_pose const *local, float density, float friction);
void rigid_body_add_sphere(unsigned body, float const *center, float radius, float density, float friction);
void rigid_body_add_capsule(unsigned body, float const *bottom, float const *top, float radius, float friction);
void rigid_body_add_mesh(unsigned body, void const *mesh);
/* a fast one does not go through what is thin */
void rigid_body_bullet(unsigned body);
void rigid_body_damping(unsigned body, float linear, float angular);
float rigid_body_mass(unsigned body);
int rigid_body_awake(unsigned body);
void rigid_body_wake(unsigned body);
void rigid_body_pose(unsigned body, struct rigid_pose *pose);
/* at once, or (a kinematic one) over the next step */
void rigid_body_place(unsigned body, struct rigid_pose const *pose);
void rigid_body_move(unsigned body, struct rigid_pose const *pose, float seconds);
void rigid_body_velocity(unsigned body, float *linear, float *angular);
void rigid_body_set_velocity(unsigned body, float const *linear, float const *angular);
void rigid_body_push(unsigned body, float const *impulse, float const *point);

/* joints, which go with their bodies. The poses are of the joint in each body:
a hinge turns around up, from low to high; a ball's forward stays within `cone`
of the first one's, and it turns around it by up to `twist`. `friction` is the
torque that holds it still */
void rigid_joint_hinge(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float low, float high, float friction);
void rigid_joint_ball(unsigned body0, unsigned body1, struct rigid_pose const *local0, struct rigid_pose const *local1,
	float cone, float twist, float friction);

#endif
