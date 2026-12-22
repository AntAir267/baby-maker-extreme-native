// Logs every SpriteBatch and device draw call the game makes, in one canonical form, so the C port's
// draw calls can be compared with the reference exactly (floats as their bits). ref/patch.py routes
// the game's calls through here (--drawlog). Same line forms as our other XNA port's draw log, plus
// the batch and device calls this game makes; the C side is src/drawlog.c:
//   D <texture> <x> <y> <src x,y,w,h|-> <rgba> <rotation> <ox> <oy> <sx> <sy> <effects> <depth>
//   S <font> "<text>" <x> <y> <rgba> <rotation> <ox> <oy> <sx> <sy> <effects> <depth>
//   B <the 16 batch matrix floats, row major>      SpriteBatch.Begin (Deferred, NonPremultiplied)
//   E                                              SpriteBatch.End
//   C <rgba>                                       GraphicsDevice.Clear
//   P <primitive type> <count>                     GraphicsDevice.DrawUserPrimitives
//   A <world> <view> <projection> {<bone>: <local transform>}  AvatarRenderer.Draw (bones left at identity omitted)
// <rgba> is Color.PackedValue (A<<24|B<<16|G<<8|R). Fonts print as SceneRenderer's fontMap index.
using System;
using System.Collections.Generic;
using System.Reflection;
using System.Text;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;

namespace BabyMaker.Ref
{
	public static class RefDraw
	{
		public static readonly List<string> Frame = new();
		public static bool On;

		static string F(float f) => BitConverter.SingleToInt32Bits(f).ToString("x8");
		static string C(Color c) => c.PackedValue.ToString("x8");
		static string Src(Rectangle? r) => r.HasValue ? $"{r.Value.X},{r.Value.Y},{r.Value.Width},{r.Value.Height}" : "-";
		static string Tex(Texture2D t) => t == null ? "null" : string.IsNullOrEmpty(t.Name) ? "?" : t.Name.Replace('\\', '/').Replace(' ', '_');

		static FieldInfo fontMapField;
		static string Font(SpriteFont f)
		{
			fontMapField ??= Type.GetType("Renderer.SceneRenderer, RenderLibrary")?.GetField("fontMap", BindingFlags.NonPublic | BindingFlags.Static);
			if (fontMapField?.GetValue(null) is Dictionary<int, SpriteFont> map)
				foreach (var kv in map) if (ReferenceEquals(kv.Value, f)) return kv.Key.ToString();
			return "?";
		}

		static void Add(string s) { if (On) Frame.Add(s); }

		public static void Draw(SpriteBatch sb, Texture2D t, Vector2 p, Rectangle? src, Color c, float rot, Vector2 o, Vector2 s, SpriteEffects fx, float depth)
		{
			Add($"D {Tex(t)} {F(p.X)} {F(p.Y)} {Src(src)} {C(c)} {F(rot)} {F(o.X)} {F(o.Y)} {F(s.X)} {F(s.Y)} {(int)fx} {F(depth)}");
			sb.Draw(t, p, src, c, rot, o, s, fx, depth);
		}

		static void S(SpriteFont f, string text, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, SpriteEffects fx, float depth)
			=> Add($"S {Font(f)} \"{text}\" {F(p.X)} {F(p.Y)} {C(c)} {F(rot)} {F(o.X)} {F(o.Y)} {F(s.X)} {F(s.Y)} {(int)fx} {F(depth)}");

		public static void DrawString(SpriteBatch sb, SpriteFont f, string text, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, SpriteEffects fx, float depth)
		{ S(f, text, p, c, rot, o, s, fx, depth); sb.DrawString(f, text, p, c, rot, o, s, fx, depth); }

		public static void DrawString(SpriteBatch sb, SpriteFont f, StringBuilder text, Vector2 p, Color c, float rot, Vector2 o, Vector2 s, SpriteEffects fx, float depth)
		{ S(f, text.ToString(), p, c, rot, o, s, fx, depth); sb.DrawString(f, text, p, c, rot, o, s, fx, depth); }

		public static void Begin(SpriteBatch sb, SpriteSortMode sort, BlendState blend, SamplerState sampler, DepthStencilState ds, RasterizerState rs, Effect e, Matrix m)
		{
			Add($"B {F(m.M11)} {F(m.M12)} {F(m.M13)} {F(m.M14)} {F(m.M21)} {F(m.M22)} {F(m.M23)} {F(m.M24)} {F(m.M31)} {F(m.M32)} {F(m.M33)} {F(m.M34)} {F(m.M41)} {F(m.M42)} {F(m.M43)} {F(m.M44)}");
			sb.Begin(sort, blend, sampler, ds, rs, e, m);
		}

		public static void End(SpriteBatch sb) { Add("E"); sb.End(); }

		public static void Clear(GraphicsDevice d, Color c) { Add($"C {C(c)}"); d.Clear(c); }

		public static void Prim<T>(GraphicsDevice d, PrimitiveType type, T[] v, int offset, int count) where T : struct, IVertexType
		{ Add($"P {(int)type} {count}"); d.DrawUserPrimitives(type, v, offset, count); }

		static string M(Matrix m) => $" {F(m.M11)} {F(m.M12)} {F(m.M13)} {F(m.M14)} {F(m.M21)} {F(m.M22)} {F(m.M23)} {F(m.M24)} {F(m.M31)} {F(m.M32)} {F(m.M33)} {F(m.M34)} {F(m.M41)} {F(m.M42)} {F(m.M43)} {F(m.M44)}";
		public static void Avatar(Matrix world, Matrix view, Matrix projection, IList<Matrix> bones)
		{
			if (!On) return;
			var s = new StringBuilder("A" + M(world) + M(view) + M(projection));
			for (int i = 0; i < bones.Count; i++) if (bones[i] != Matrix.Identity) s.Append($" {i}:").Append(M(bones[i]));
			Add(s.ToString());
		}

		public static ulong Hash()
		{
			ulong h = 14695981039346656037UL;
			foreach (string line in Frame)
			{
				foreach (byte b in Encoding.UTF8.GetBytes(line)) h = (h ^ b) * 1099511628211UL;
				h = (h ^ 10) * 1099511628211UL;
			}
			return h;
		}
	}
}
