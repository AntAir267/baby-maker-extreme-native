// --physcheck FILE: a fixed physics scene run through the game's own Farseer (decompiled, as the
// reference runs it), with every body's state printed after each step. tools/physcheck.c runs the
// same scene through the C port; the two outputs must be identical. Runs before the game creates
// any physics object, so the global Geom id counter starts the same on both sides.
using System;
using System.Collections.Generic;
using System.IO;
using FarseerGames.FarseerPhysics;
using FarseerGames.FarseerPhysics.Collisions;
using FarseerGames.FarseerPhysics.Dynamics;
using FarseerGames.FarseerPhysics.Dynamics.Joints;
using FarseerGames.FarseerPhysics.Factories;
using Microsoft.Xna.Framework;

namespace BabyMaker.Ref
{
	public static class PhysCheck
	{
		static string H(float f) => BitConverter.SingleToInt32Bits(f).ToString("x8");

		public static void Run(string path)
		{
			using var w = new StreamWriter(path) { NewLine = "\n" };
			var sim = new PhysicsSimulator(new Vector2(0f, 170f));
			var bodies = new List<Body>();
			var geoms = new List<Geom>();

			Body floor = BodyFactory.Instance.CreateRectangleBody(sim, 3000f, 100f, 1f);
			floor.IsStatic = true;
			floor.Position = new Vector2(1500f, 650f);
			Geom floorG = GeomFactory.Instance.CreateRectangleGeom(sim, floor, 3000f, 100f, Vector2.Zero, 0f, 0f);
			floorG.FrictionCoefficient = 0.5f; floorG.RestitutionCoefficient = 0.5f;
			bodies.Add(floor); geoms.Add(floorG);

			Body roof = BodyFactory.Instance.CreateRectangleBody(sim, 3000f, 100f, 1f);
			roof.IsStatic = true;
			roof.Position = new Vector2(1500f, -150f);
			Geom roofG = GeomFactory.Instance.CreateRectangleGeom(sim, roof, 3000f, 100f, Vector2.Zero, 0f, 0f);
			roofG.FrictionCoefficient = 0f; roofG.RestitutionCoefficient = 0.5f;
			bodies.Add(roof); geoms.Add(roofG);

			for (int i = 0; i < 6; i++)
			{
				var v = new Vertices();
				v.Add(new Vector2(-30f, -20f)); v.Add(new Vector2(30f, -20f));
				v.Add(new Vector2(30f, 20f)); v.Add(new Vector2(-30f, 20f));
				Body b = BodyFactory.Instance.CreatePolygonBody(sim, v, 1f);
				b.Position = new Vector2(300f + i * 90f, 200f - i * 30f);
				v.SubDivideEdges(20f);
				Geom g = GeomFactory.Instance.CreatePolygonGeom(sim, b, v, Vector2.Zero, 0f, 8f);
				g.FrictionCoefficient = 0.5f; g.RestitutionCoefficient = 0.2f;
				b.Mass = i % 3 == 0 ? 0.5f : i % 3 == 1 ? 2f : 5f;
				b.LinearDragCoefficient = 0f;
				b.RotationalDragCoefficient = 5f;
				bodies.Add(b); geoms.Add(g);
			}
			Body b0 = bodies[2], b1 = bodies[3];
			var rj = JointFactory.Instance.CreateRevoluteJoint(sim, b0, b1, (b0.Position + b1.Position) / 2f);
			rj.Softness = 1f;
			var aj = JointFactory.Instance.CreateAngleJoint(sim, b0, b1);
			aj.Softness = 0.98f;

			int calls = 0;
			geoms[4].OnCollision = (Geom g1, Geom g2, ContactList cl) =>
			{
				calls++;
				w.WriteLine($"cb {g1.Id} {g2.Id} n={cl.Count} p={H(cl[0].Position.X)},{H(cl[0].Position.Y)}");
				if (calls == 1) { bodies[5].Mass = 0.01f; geoms[5].CollisionEnabled = false; }
				return true;
			};

			b0.ApplyImpulse(new Vector2(400f, -300f) * 0.85f);
			for (int step = 0; step < 480; step++)
			{
				if (step == 200) { sim.Remove(geoms[6]); sim.Remove(bodies[6]); }
				if (step == 260) { sim.Add(geoms[6]); sim.Add(bodies[6]); }
				if (step == 300) bodies[7].LinearVelocity = new Vector2(-200f, -100f);
				sim.Update(0.016f);
				w.Write(step);
				foreach (Body b in bodies)
					w.Write($" {H(b.Position.X)},{H(b.Position.Y)},{H(b.Rotation)},{H(b.LinearVelocity.X)},{H(b.LinearVelocity.Y)},{H(b.AngularVelocity)}");
				w.Write($" arb={sim.ArbiterList.Count}");
				w.WriteLine();
			}
			w.WriteLine($"callbacks {calls}");
		}
	}
}
