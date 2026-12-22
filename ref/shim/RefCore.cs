// Shared state of the reference build (its own assembly, RefShim, so the game's libraries and the
// harness can both use it): options, scripted pad, event log, deterministic game clock, input.
using System;
using System.Collections.Generic;
using System.Globalization;
using System.IO;
using Microsoft.Xna.Framework;
using Microsoft.Xna.Framework.Graphics;
using Microsoft.Xna.Framework.Input;

namespace BabyMaker.Ref
{
	public static class RefCore
	{
		public static bool Test;
		public static int Seed = Environment.TickCount;
		public static string GameDir = ".";
		public static string SaveDir = Path.Combine(Environment.GetFolderPath(Environment.SpecialFolder.LocalApplicationData), "babymaker-ref");
		public static string ProfileName = "Player";
		public static Microsoft.Xna.Framework.GamerServices.AvatarBodyType AvatarBody = Microsoft.Xna.Framework.GamerServices.AvatarBodyType.Male;
		public static bool WideScreen = true;
		public static GamePadState ScriptedPad;
		public static bool PadConnected = true;
		public static GraphicsDevice Device;
		public static readonly List<string> Events = new();

		public static void Event(string e) { Events.Add(e); }

		// Set by the harness for --drawlist: called with SpriteManager's sorted list before it's cleared.
		public static Action<System.Collections.IList> DrawListHook;

		// XNA's fixed step is 166,667 ticks; the game reads ElapsedGameTime.Milliseconds (16).
		// Test runs use that exact value whatever the real time between updates was.
		static readonly TimeSpan fixedStep = TimeSpan.FromTicks(166667);
		public static TimeSpan Elapsed(GameTime t) => Test ? fixedStep : t.ElapsedGameTime;

		// XNA 3.1's Color(Color rgb, float alpha): same RGB, alpha = clamp(alpha) * 255 rounded
		// [guess: rounding to nearest, as XNA's packed-colour conversions do].
		public static Color WithAlpha(Color rgb, float alpha)
		{
			rgb.A = (byte)MathF.Round(Math.Clamp(alpha, 0f, 1f) * 255f);
			return rgb;
		}
	}

	// SceneRenderer.sm_rand: the game's seeded Random, counting NextDouble calls (dump field rand=).
	// A class derived from Random still runs the seeded legacy generator through Sample().
	public sealed class CountingRandom : Random
	{
		public static long Calls;
		public CountingRandom(int seed) : base(seed) { }
		public override double NextDouble() { Calls++; return base.NextDouble(); }
	}

	// The game's physics thread handshake (two AutoResetEvents) made synchronous: Set() on the "go"
	// event runs one pass of the thread's loop body right there; WaitOne() never blocks. A Set()
	// before the body is attached is remembered and runs when it is (the thread would have woken
	// on the pending signal once started).
	public sealed class RefSyncEvent
	{
		Action onSet;
		bool pending;
		public RefSyncEvent(bool initialState) { }
		public Action OnSet { set { onSet = value; if (pending) { pending = false; value(); } } }
		public bool Set() { if (onSet == null) pending = true; else onSet(); return true; }
		public bool WaitOne() => true;
	}

	public static class RefInput
	{
		static readonly GamePadCapabilities connectedCaps = MakeCaps(true);
		static readonly GamePadCapabilities absentCaps = MakeCaps(false);

		static GamePadCapabilities MakeCaps(bool connected)
		{
			object c = new GamePadCapabilities();
			if (connected)
				foreach (string p in new[] { "IsConnected", "HasLeftVibrationMotor", "HasRightVibrationMotor" })
					typeof(GamePadCapabilities).GetProperty(p).SetValue(c, true);
			return (GamePadCapabilities)c;
		}

		public static GamePadState GetState(PlayerIndex index) => GetState(index, GamePadDeadZone.IndependentAxes);

		public static GamePadState GetState(PlayerIndex index, GamePadDeadZone deadZone)
		{
			if (RefCore.Test)
				return index == PlayerIndex.One && RefCore.PadConnected ? RefCore.ScriptedPad : default;
			// Interactive: every controller drives player one.
			if (index != PlayerIndex.One)
				return default;
			Buttons held = 0;
			Vector2 ls = Vector2.Zero, rs = Vector2.Zero;
			float lt = 0, rt = 0;
			bool any = false;
			for (int i = 0; i < 4; i++)
			{
				var s = GamePad.GetState((PlayerIndex)i, deadZone);
				if (!s.IsConnected) continue;
				any = true;
				foreach (Buttons b in Enum.GetValues(typeof(Buttons)))
					if (s.IsButtonDown(b)) held |= b;
				if (s.ThumbSticks.Left.LengthSquared() > ls.LengthSquared()) ls = s.ThumbSticks.Left;
				if (s.ThumbSticks.Right.LengthSquared() > rs.LengthSquared()) rs = s.ThumbSticks.Right;
				lt = Math.Max(lt, s.Triggers.Left); rt = Math.Max(rt, s.Triggers.Right);
			}
			return any ? new GamePadState(ls, rs, lt, rt, held) : default;
		}

		public static GamePadCapabilities GetCapabilities(PlayerIndex index)
		{
			if (RefCore.Test)
				return index == PlayerIndex.One && RefCore.PadConnected ? connectedCaps : absentCaps;
			return GamePad.GetCapabilities(index);
		}

		public static bool SetVibration(PlayerIndex index, float left, float right)
		{
			if (left != 0f || right != 0f)
				RefCore.Event(string.Create(CultureInfo.InvariantCulture,
					$"rumble {(int)index} {BitConverter.SingleToInt32Bits(left):x8} {BitConverter.SingleToInt32Bits(right):x8}"));
			if (RefCore.Test) return true;
			for (int i = 0; i < 4; i++) GamePad.SetVibration((PlayerIndex)i, left, right);
			return true;
		}

		// The Xbox has no mouse, and a keyboard only as an optional chatpad: test runs have neither.
		public static KeyboardState GetKeyboard() => RefCore.Test ? default : Keyboard.GetState();
		public static MouseState GetMouse() => default;
	}

}
