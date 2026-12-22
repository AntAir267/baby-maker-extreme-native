# Farseer 2.1.2 C port: notes

Ported from `work/ref-src/FarseerPhysics/` (the decompiled, patched Farseer the FNA reference build
runs). Only the subset the game reaches. Checked by tests/physcheck.sh and by full-game lockstep
(DESIGN.md "Physics").

## File map

| C file | C# source |
|---|---|
| `src/xmath.h` | FNA `Vector2.cs`, `Matrix.cs` (CreateRotationZ, CreateTranslation, Multiply, Add, Transpose, Invert), `MathHelper.cs` (Lerp, Clamp); C# runtime helpers: `(int)` casts, `Math.Max/Min/Sign/Abs`, `(float)Math.Sqrt` |
| `farseer.h` | public API and structs for everything below |
| `fs_internal.h` | the C# `internal` members shared between files |
| `legacy_sort.c` | `ref/shim/LegacySort.cs` (List.Sort as .NET 2.0-4.0) |
| `vertices.c` | `Collisions/Vertices.cs` (306-832 reachable part), `ContactList.cs` IndexOfSafe, List helpers |
| `body.c` | `Dynamics/Body.cs`, `Factories/BodyFactory.cs` |
| `geom.c` | `Collisions/Geom.cs`, `AABB.cs`, `DistanceGrid.cs`, `DistanceGridData.cs`, `Feature.cs`, `Factories/GeomFactory.cs` |
| `joints.c` | `Dynamics.Joints/Joint.cs`, `RevoluteJoint.cs`, `AngleJoint.cs`, `Factories/JointFactory.cs` |
| `arbiter.c` | `Dynamics/Arbiter.cs`, `ArbiterList.cs`, `Collisions/GeomPairBitmap.cs`, `CollisionIdGenerator.cs`, `Pool.cs` |
| `broadphase.c` | `Collisions/SelectiveSweepCollider.cs` |
| `simulator.c` | `PhysicsSimulator.cs`, `GenericList.cs` (RemoveDisposed), `Controllers/Controller.cs`, `ScalingController.cs` |

Each function has a comment naming the C# method and its line in the decompile.

## Left out (unreachable in the game)
- SAT and every `NarrowPhaseCollider.SAT` branch (the static is never changed), Polygon, other
  broad phases, `Geom.Collide(point)/Collide(geom)/FastCollide`, `PhysicsSimulator.Collide*`.
- Springs and SpringList (always empty), all joints but Revolute/Angle, all controllers but
  ScalingController (ported in full; it changes only its own fields), Path, Complex/Spring/
  ControllerFactory, interpolators, ConvertUnits, Vertices beyond the ones the game reaches.
- Geom clone ctor (`ConstructClone`, `DistanceGrid.Copy`), `Body(Body)` copy ctor,
  `CreateCircleBody/Geom` (dead code). Easy to add if a caller turns out live.
- `Dispose()` of Geom/Body/Joint/Controller (dead: `CleanObject` has no caller). The
  `is_disposed_` flags and every `RemoveDisposed`/`Validate`/`ProcessDisposedGeoms` path are kept,
  so adding Dispose later is one function each.
- Events with no subscribers: GenericList Added/Removed, Joint.Broke, JointUpdated,
  OnBroadPhaseCollision, OnSeparation, Body.Disposed. Stopwatch diagnostics (EnableDiagnostics never set).
- `Geom._collisionIgnores`: never filled (no IgnoreCollisionWith caller), so
  `fs_geom_is_geometry_ignored` returns false.

## Quirks kept (A4/A5 plus ones found while porting)
- Same list orders everywhere: GeomList/BodyList/JointList/ControllerList/ArbiterList, add/remove
  queues processed in C# order, `List.Remove` = first match, `RemoveAll` order-preserving.
- Pool<Arbiter> is a LIFO stack pre-filled with 128 arbiters per simulator (and per `Clear()`).
  Pooled arbiters are never Reset: a recycled arbiter keeps its old ContactList, so warm-start
  impulses carry over when ContactIds match.
- `ProcessRemovedItems` does `Pool.Insert(list[k]); list.Remove(list[k])`, and `Remove` uses
  `Arbiter.Equals` (same A and B). With duplicate arbiters for one pair this removes the earlier
  one and can push the later one onto the pool twice; ported literally. Because of that, arbiters
  are tracked in `sim->all_arbiters_` and freed only on Clear/free.
- Duplicate arbiters can really happen: `PrepareForBroadphaseCollision` re-marks the pair bitmap
  with the CollisionIds from the PREVIOUS step, then renumbers the geoms. After a geom leaves
  GeomList the ids shift, the marks land on the wrong pairs, and the broad phase can add a second
  arbiter for a pair that already has one (two narrow phases, OnCollision twice). [guess: read from
  the code; not seen in a run yet]
- GeomPairBitmap keeps `_geomCount` at the largest count seen (index uses it, not the current count).
- Global Geom id counter (`Geom._newId`, starts at -1, never reset in the game). Decides Arbiter
  A/B order, which OnCollision fires first, ContactIds. `fs_geom_reset_id_counter` exists for tests only.
- Distance grid stored on the geom instead of a static Dictionary keyed by id (lookup-only; same).
  Rectangles with grid size 0 use 0.1 x the shortest side of the WORLD AABB at creation time.
- Body.Mass setter leaves the moment of inertia; CreatePolygonBody writes `position` directly
  (no Updated); `_changed` is never cleared, so Updated (geom refresh) fires every step after the
  first move.
- Body.Updated is a list of geoms in subscription order (Delegate.Combine); Remove takes the last match.
- CreatePolygonGeom re-centres the caller's Vertices in place; SetVertices reverses it in place
  when not CCW. The game must pass its own `fs_vertices *` (shared lists drift the same way).
- RevoluteJoint adds Softness to K.M11 and K.M12; Update adds `_matrix.M41/M42` (always 0) like the C#.
- `PreStepImpulse`: kNormal = (m + a) + b but kTangent = m + (a + b) (compound `+=`).
- Rotation wrap uses `(int)(rot / 6.2831855f)` with .NET 9 saturation, `num--` if negative.
- Stub comparer inconsistent for equal begin/begin or end/end stubs; stubs persist and are
  re-sorted every step by the legacy quicksort (order depends on last step's order).
- `LinkedList` of current bodies kept as an intrusive list; a removed wrapper is unlinked before
  it is freed (the C# leaves it in a list that is cleared before next use, so nothing observable).
- Math: `(float)Math.Sqrt` as `(float)sqrt((double)x)`, `Math.Floor/Ceiling` in double then the
  saturating int cast, `(float)Math.Cos/Sin` of the float widened to double, `Matrix.Invert` with
  FNA's double intermediates, `Math.Max/Min` with .NET Core's NaN/-0 rules, `Math.Sign(NaN)` throws.
- Where the C# would throw (Math.Sign(NaN), argument checks, index errors, LinkedList misuse), the
  port calls `cs_throw` (default: print and abort). A harness can override it.

## Doubts
- [guess] api-surface.md A5 #1 says "port .NET's introsort"; this follows the brief and DESIGN.md
  instead: the reference routes Farseer's sorts through `ref/shim/LegacySort.cs`, so that is what
  is ported. The LegacySort port adds index checks the C# Span would make (i/j running off the
  array with an inconsistent comparer); never expected to fire.
- [guess] `cos`/`sin` must come from the same libm as the reference's .NET runtime (on Linux .NET
  calls the C runtime's cos/sin). A different libm (or a non-glibc build, e.g. Windows) can differ by 1 ulp.
- [guess] `Math.Max/Min(float)` semantics taken from .NET Core 3.0+ source as I remember it
  (IEEE 754:2019 maximum/minimum). Only matters for NaN or +-0 ties.
- [guess] .NET's float->int saturation (NaN -> 0, clamp) is .NET 9+; the reference's runtime
  version was not checked here.
- DistanceGridData index bounds: the C# would throw IndexOutOfRange on a bad index; the port calls
  cs_throw. Should be impossible because of AABB.Contains' 1e-5 margin.
- Geom default `in_simulation = true` before the geom is ever added (as the C# initialiser).

## For the game-side port
- Lists: `sim->geom_list.items[i]` (void*, assign to `fs_geom *`), `.count`.
  `ControllerList.Contains(c)` = `fs_ptr_list_contains(&sim->controller_list, c)`.
- Public C# fields are struct fields: `g->friction_coefficient`, `g->restitution_coefficient`,
  `g->collision_categories`, `g->collides_with`, `g->collision_enabled`, `g->collision_group`,
  `g->aabb.min.X`, `g->body`; `b->linear_velocity`, `b->linear_drag_coefficient`,
  `b->rotational_drag_coefficient`, `b->enabled`, `b->angular_velocity`; `j->softness`, `j->enabled`.
- Getters read the backing fields: Body.Position = `b->position`, Rotation = `b->rotation`,
  Mass = `b->mass`, IsStatic = `b->is_static`. Setters with side effects are functions:
  `fs_body_set_mass/set_position/set_rotation/set_is_static`, `fs_body_reset_dynamics`,
  `fs_revolute_joint_set_anchor` (RevoluteJoint.Anchor = ...).
- OnCollision: set `g->on_collision = handler; g->on_collision_user = obj;` handler is
  `bool f(fs_geom *g1, fs_geom *g2, fs_contact_list *cl, void *user)`; `contactList[0].Position` =
  `cl->items[0].position`. The handler may set mass, collision flags and create/add joints.
- Factories take the simulator first (NULL = the overload without one) and add to it:
  `fs_body_factory_create_rectangle_body(sim, w, h, 1)`, `fs_body_factory_create_polygon_body(sim, verts, 1)`,
  `fs_geom_factory_create_rectangle_geom(sim, body, w, h, offset, 0, grid)`,
  `fs_geom_factory_create_polygon_geom(sim, body, verts, offset, 0, 8)`,
  `fs_joint_factory_create_revolute_joint(sim, b1, b2, anchor)`, `fs_joint_factory_create_angle_joint(sim, b1, b2)`.
- `new PhysicsSimulator(g)` = `fs_sim_new(g)`; `Update(dt)` = `fs_sim_update(sim, dt)`; `Clear()` =
  `fs_sim_clear(sim)`. PhysicsObjectManager.Clear builds a new sim and drops the old: call
  `fs_sim_clear(old)` then `fs_sim_free(old)` (free is the GC's part; bodies/geoms/joints survive).
- `fs_legacy_sort` is generic (element size + comparer with ctx) for the game's own List.Sort calls.
- The game owns bodies/geoms/joints/controllers/Vertices; nothing in the simulator frees them.
